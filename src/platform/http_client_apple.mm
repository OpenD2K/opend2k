// NSURLSession backend of platform/http_client.hpp (macOS + iOS). Compiled with ARC
// (CMakeLists.txt). An ephemeral session: no cookies, no cache, no credentials; redirects are
// followed only to https:// URLs (NSURLSession already refuses https -> http under ATS, this
// makes it explicit). The plain-http local test server works because ATS exempts IP addresses
// and localhost.

#include "platform/http_backends.hpp"

#import <Foundation/Foundation.h>

#include <algorithm>
#include <string>

using d2k::platform::http::Callbacks;
using d2k::platform::http::Request;
using d2k::platform::http::Response;

@interface D2kHttpDelegate : NSObject <NSURLSessionDataDelegate>
@end

@implementation D2kHttpDelegate {
@public
    const Callbacks* cb;
    const std::atomic<bool>* cancel;
    Response* resp;
    dispatch_semaphore_t done;
    bool writeFailed, aborted, badRedirect, stay, wantError, inError;  // stay: no redirects (uploads, keys)
}

- (void)URLSession:(NSURLSession*)session
                          task:(NSURLSessionTask*)task
    willPerformHTTPRedirection:(NSHTTPURLResponse*)response
                    newRequest:(NSURLRequest*)request
             completionHandler:(void (^)(NSURLRequest*))completionHandler {
    const bool https = [[[request.URL scheme] lowercaseString] isEqualToString:@"https"];
    if (stay || !https) badRedirect = true;
    completionHandler(badRedirect ? nil : request);  // nil: the redirect response becomes the final one
}

- (void)URLSession:(NSURLSession*)session
              dataTask:(NSURLSessionDataTask*)dataTask
    didReceiveResponse:(NSURLResponse*)response
     completionHandler:(void (^)(NSURLSessionResponseDisposition))completionHandler {
    const int status = [response isKindOfClass:[NSHTTPURLResponse class]] ? int(((NSHTTPURLResponse*)response).statusCode) : 0;
    resp->status = status;
    resp->partial = status == 206;
    resp->contentLength = response.expectedContentLength >= 0 ? std::int64_t(response.expectedContentLength) : -1;
    if (status < 200 || status >= 300 || cancel->load()) {
        inError = wantError && !cancel->load() && status >= 400;
        completionHandler(inError ? NSURLSessionResponseAllow : NSURLSessionResponseCancel);
        return;
    }
    if (cb->onStart && !cb->onStart(status, resp->partial, resp->contentLength)) {
        aborted = true;
        completionHandler(NSURLSessionResponseCancel);
        return;
    }
    completionHandler(NSURLSessionResponseAllow);
}

- (void)URLSession:(NSURLSession*)session dataTask:(NSURLSessionDataTask*)dataTask didReceiveData:(NSData*)data {
    if (cancel->load() || writeFailed) {
        [dataTask cancel];
        return;
    }
    if (inError) {
        const std::size_t room = d2k::platform::http::kMaxErrorBody - resp->errorBody.size();
        const std::size_t n = std::min<std::size_t>(room, data.length);
        if (n > 0) {
            NSData* part = [data subdataWithRange:NSMakeRange(0, n)];
            resp->errorBody.append(static_cast<const char*>(part.bytes), n);
        }
        if (n == room) [dataTask cancel];
        return;
    }
    __block bool ok = true;
    [data enumerateByteRangesUsingBlock:^(const void* bytes, NSRange range, BOOL* stop) {
        if (cb->onData && !cb->onData(bytes, range.length)) {
            ok = false;
            *stop = YES;
        }
    }];
    if (!ok) {
        writeFailed = true;
        [dataTask cancel];
    }
}

- (void)URLSession:(NSURLSession*)session
                        task:(NSURLSessionTask*)task
             didSendBodyData:(int64_t)bytesSent
              totalBytesSent:(int64_t)totalBytesSent
    totalBytesExpectedToSend:(int64_t)totalBytesExpectedToSend {
    if (cb->onSent && totalBytesSent > 0) cb->onSent(std::size_t(totalBytesSent));
}

- (void)URLSession:(NSURLSession*)session task:(NSURLSessionTask*)task didCompleteWithError:(NSError*)error {
    if (cancel->load()) {
        resp->cancelled = true;
        resp->error = "cancelled";
    } else if (writeFailed) {
        resp->error = "write failed";
    } else if (aborted) {
        resp->error = "aborted";
    } else if (badRedirect) {
        resp->error = stay ? "refused a redirect" : "refused a redirect to a non-https URL";
    } else if (resp->status != 0 && (resp->status < 200 || resp->status >= 300)) {
        resp->error = "HTTP " + std::to_string(resp->status);
    } else if (error) {
        resp->error = std::string([[error localizedDescription] UTF8String] ?: "network error");
    } else if (resp->status == 0) {
        resp->error = "no response";
    } else {
        resp->ok = true;
    }
    dispatch_semaphore_signal(done);
}

@end

namespace d2k::platform::http::native {

const char* name() { return "NSURLSession"; }

bool available(std::string*) { return true; }

Response perform(const Request& req, std::span<const std::uint8_t> body, const Callbacks& cb, const std::atomic<bool>& cancel) {
    Response r;
    @autoreleasepool {
        NSURL* url = [NSURL URLWithString:[NSString stringWithUTF8String:req.url.c_str()]];
        if (!url) {
            r.error = "bad URL";
            return r;
        }
        NSURLSessionConfiguration* cfg = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        cfg.HTTPCookieStorage = nil;
        cfg.HTTPShouldSetCookies = NO;
        cfg.URLCache = nil;
        cfg.URLCredentialStorage = nil;
        cfg.requestCachePolicy = NSURLRequestReloadIgnoringLocalCacheData;
        cfg.timeoutIntervalForRequest = req.stallTimeoutSec;  // idle time between packets
        cfg.timeoutIntervalForResource = 6 * 3600;
        cfg.waitsForConnectivity = NO;

        D2kHttpDelegate* d = [[D2kHttpDelegate alloc] init];
        d->cb = &cb;
        d->cancel = &cancel;
        d->resp = &r;
        d->done = dispatch_semaphore_create(0);
        d->writeFailed = d->aborted = d->badRedirect = false;
        d->stay = !body.empty() || !req.bearer.empty();
        d->wantError = req.wantErrorBody;
        d->inError = false;
        NSOperationQueue* q = [[NSOperationQueue alloc] init];
        q.maxConcurrentOperationCount = 1;
        NSURLSession* session = [NSURLSession sessionWithConfiguration:cfg delegate:d delegateQueue:q];

        NSMutableURLRequest* rq = [NSMutableURLRequest requestWithURL:url];
        rq.HTTPMethod = body.empty() ? @"GET" : @"POST";
        if (!body.empty()) {
            [rq setValue:@"application/octet-stream" forHTTPHeaderField:@"Content-Type"];
            rq.HTTPBody = [NSData dataWithBytes:body.data() length:body.size()];
        }
        [rq setValue:[NSString stringWithUTF8String:userAgent().c_str()] forHTTPHeaderField:@"User-Agent"];
        [rq setValue:@"*/*" forHTTPHeaderField:@"Accept"];
        if (!req.bearer.empty())
            [rq setValue:[NSString stringWithUTF8String:("Bearer " + req.bearer).c_str()] forHTTPHeaderField:@"Authorization"];
        if (req.rangeEnd >= 0)
            [rq setValue:[NSString stringWithFormat:@"bytes=%lld-%lld", (long long)req.resumeFrom, (long long)req.rangeEnd]
                forHTTPHeaderField:@"Range"];
        else if (req.resumeFrom > 0)
            [rq setValue:[NSString stringWithFormat:@"bytes=%lld-", (long long)req.resumeFrom] forHTTPHeaderField:@"Range"];
        NSURLSessionDataTask* task = [session dataTaskWithRequest:rq];
        [task resume];
        bool cancelSent = false;
        while (dispatch_semaphore_wait(d->done, dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC)) != 0) {
            if (cancel.load() && !cancelSent) {
                cancelSent = true;
                [task cancel];
            }
        }
        [session finishTasksAndInvalidate];  // releases the delegate
    }
    return r;
}

}  // namespace d2k::platform::http::native
