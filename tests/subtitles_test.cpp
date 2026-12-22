// Deliberately synthetic. The test binary and fixture need no game files.
#include "formats/subtitles.hpp"

#include <cstdio>
#include <string>

namespace {
int failures;
#define TEST(x)                                                                                                                    \
    do {                                                                                                                           \
        if (!(x)) {                                                                                                                \
            ++failures;                                                                                                            \
            std::fprintf(stderr, "%s:%d %s\n", __FILE__, __LINE__, #x);                                                            \
        }                                                                                                                          \
    } while (false)
using namespace d2k::formats::subtitles;

void timing() {
    const std::string source = "\xef\xbb\xbf"
                               "1\r\n00:00:00,250 --> 00:00:02,000\r\n  A   blue\r\nlamp.\r\n\r\n"
                               "2\r\n00:00:01.980 --> 00:00:03.050\r\n <i>Après demain.</i>\r\n\r\n"
                               "3\r\n01:02:03,405 --> 01:02:05,125\r\n门开了。";
    const auto t = parse(source);
    TEST(t.size() == 3);
    if (t.size() != 3) return;
    TEST(t[0] == (Cue{250, 1980, "A blue lamp."}));
    TEST(t[1] == (Cue{1980, 3050, "Après demain."}));
    TEST(t[2] == (Cue{3723405, 3725125, "门开了。"}));
    TEST(!active(t, -3) && !active(t, 249));
    TEST(active(t, 250) == &t[0] && active(t, 1979) == &t[0]);
    TEST(active(t, 1980) == &t[1] && !active(t, 3050));
    TEST(active(t, 3725124) == &t[2] && !active(t, 3725125));
    TEST(active(t, 257) == &t[0]); // rewind and resume
    TEST(parse(encode(t)) == t);
    TEST(!active({}, 0));
    TEST(parse("00:00:01,000 --> 00:00:02,999\nLamp.\n").size() == 1);
}
void badInput() {
    const std::string timing = "1\n00:00:00,000 --> 00:00:01,000\n";
    for (auto line : {"00:00:00,000 --> 00:00:00,000", "00:00:03,000 --> 00:00:01,000", "00:75:03,000 --> 00:80:01,000",
                      "00:00:62,000 --> 00:01:06,000", "00:00:00,000 --> 00:00:09,1000", "00:00:00,000 -> 00:00:01,000",
                      "00:00:00,000 --> 99:00:00,000 extra", "00:00:00,000 --> 00:00:0x,000"})
        TEST(parse(std::string(line) + "\nLine\n").empty());
    TEST(parse(timing).empty());
    TEST(parse(timing + "  \r\n").empty());
    TEST(parse(timing + "OK\n\n2\nbad data\nLine").empty());
    TEST(parse(timing + "OK\n\n" + timing + "Second").empty());
    TEST(parse(timing + std::string("abc\0d", 5)).empty());
    TEST(parse(timing + "\xc0\x80").empty());
    TEST(parse(timing + "\xed\xa0\x80").empty());
    TEST(parse(timing + "\xf4\x90\x80\x80").empty());
    TEST(parse(timing + "missing \xe3\x81").empty());
    TEST(parse(timing + std::string(kMaxCueBytes + 1, 'a')).empty());
    TEST(parse(std::string(kMaxFile + 1, ' ')).empty());
    TEST(encode(Track{{20, 2, "Backwards"}}).empty());
}
void cache() {
    const std::string digest(64, 'a');
    const auto id = movieId(false, "C:\\A\\B\\EXAMPLE_E.VQA", digest);
    TEST(id == movieId(false, "/tmp/example_e.vqa", digest));
    TEST(!id.empty() && id.find("example_e") != std::string::npos);
    TEST(movieId(true, "EXAMPLE_E.STR", digest) != id);
    TEST(movieId(false, "EXAMPLE_E.VQA", std::string(64, 'b')) != id);
    TEST(movieId(false, "a.vqa", "").empty());
    for (auto lang : {"en", "fr", "de", "es", "nl", "ru", "uk", "zh-CN"}) {
        const auto f = fileName(id, lang);
        TEST(supportedLanguage(lang) && f == id + "." + lang + ".srt");
    }
    for (auto lang : {"", "/", "..", "zzz", "../../evil", "es/name", "auto", "en\\\\.."})
        TEST(!supportedLanguage(lang) && fileName(id, lang).empty());
    TEST(fileName("../x", "uk").empty());
    TEST(fileName("x:y", "fr").empty());
    TEST(fileName("", "fr").empty());
    TEST(fileName(movieId(false, "../../../_.vqa", digest), "de").find('/') == std::string::npos);
}
void wordTiming() {
    // Word timestamps can extend to the next voice after several silent
    // seconds. Do not leave a caption across that gap.
    const std::string words = R"({"result":{"language":"en"},"transcription":[
        {"offsets":{"from":0,"to":100},"text":""},
        {"offsets":{"from":5200,"to":6010},"text":" The"},
        {"offsets":{"from":6010,"to":6770},"text":" bridge"},
        {"offsets":{"from":6770,"to":15210},"text":" opens."},
        {"offsets":{"from":15210,"to":16200},"text":" Step"},
        {"offsets":{"from":16200,"to":16900},"text":" outside."}]})";
    auto rec = fromWhisper(words,
                           "whisper_vad_segments_from_probs: VAD segment 0: start = 5.20, end = 7.30 (duration: 2.10)\n"
                           "whisper_vad_segments_from_probs: VAD segment 1: start = 15.10, end = 16.90 (duration: 1.80)\n",
                           17500);
    TEST(rec.language == "en" && rec.cues.size() == 2);
    if (rec.cues.size() == 2) {
        const auto& a = rec.cues[0];
        const auto& b = rec.cues[1];
        TEST(a.text == "The bridge opens." && b.text == "Step outside.");
        TEST(a.start >= 5000 && a.start <= 5250 && a.end >= 7150 && a.end < 8000);
        TEST(b.start > 14800 && b.start <= 15210 && b.end <= 17500);
        TEST(!active(rec.cues, 4150) && !active(rec.cues, 14800) && active(rec.cues, 16650));
        TEST(parse(encode(rec.cues)) == rec.cues);
    }
    const auto fallback = fromWhisper(words, "", 17500);
    TEST(fallback.cues.size() == 2 && !active(fallback.cues, 14200));
    TEST(fromWhisper("{}", "", 5000).cues.empty());
    TEST(fromWhisper(words, "", -1).cues.empty());
    TEST(fromWhisper(R"({"transcription":[]})", "", 2000).cues.empty());
    const auto zh = fromWhisper(R"({"result":{"language":"zh"},"transcription":[
        {"offsets":{"from":0,"to":300},"text":"双"},{"offsets":{"from":300,"to":800},"text":"手"},
        {"offsets":{"from":800,"to":900},"text":"。"}]})",
                                "", 899);
    TEST(zh.language == "zh-CN" && zh.cues.size() == 1 && zh.cues[0].text == "双手。" && zh.cues[0].end <= 899);
    std::string many = R"({"result":{"language":"nl"},"transcription":[)";
    for (int i = 0; i < 80; i++) {
        if (i) many += ",";
        many += "{\"offsets\":{\"from\":" + std::to_string(i * 250) + ",\"to\":" + std::to_string(i * 250 + 240) +
                "},\"text\":\" test\"}";
    }
    many += "]}";
    const auto split = fromWhisper(many, "", 20000);
    TEST(split.cues.size() > 4 && parse(encode(split.cues)) == split.cues);
    int count = 0;
    for (const auto& c : split.cues) {
        TEST(c.end - c.start <= 6500 && c.text.size() <= 72);
        for (char a : c.text) count += a == 's';
    }
    TEST(count == 80);
}
void recovery() {
    std::string data = R"({"result":{"language":"en"},"transcription":[)";
    for (int i = 0; i < 32; ++i) {
        if (i) data += ",";
        data += R"({"offsets":{"from":)" + std::to_string(i * 430) + R"(,"to":)" + std::to_string(i * 430 + 390) +
                R"(},"text":" vehicle)" + std::to_string(i) + R"(","tokens":[{"id":346,"p":0.83}]})";
    }
    data += "]}";
    const auto normal = fromWhisper(data, "", 16000);
    TEST(normal.cues.size() >= 4);
    TEST(fromWhisper(data, "", 16000, true).cues == normal.cues);
    for (auto at = data.find("0.83"); at != std::string::npos; at = data.find("0.83")) data.replace(at, 4, "0.25");
    TEST(fromWhisper(data, "", 16000, true).cues.empty());
    TEST(fromWhisper(data, "", 16000).cues == normal.cues);
    TEST(fromWhisper(R"({"result":{"language":"en"},"transcription":[
        {"offsets":{"from":500,"to":15000},"text":" noise","tokens":[{"id":346,"p":0.99}]}]})",
                     "", 16000, true)
             .cues.empty());
    Track a{{1200, 3800, "Lower deck."}, {3800, 4200, "Now."}, {6100, 7060, "Next vehicle to the ramp."}, {7060, 9960, "Fine."}};
    giveReadingTime(a, 10000, false);
    TEST(a[0].start == 1200 && a[0].end == 3800);
    TEST(a[1].start == 3800 && a[1].end == 4700);
    TEST(a[2].end - a[2].start >= 1120 && a[2].end == a[3].start);
    TEST(a[3].start <= 7320 && a[3].end == 9960);
    TEST(parse(encode(a)) == a);
    Track b{{0, 100, "Short."}, {100, 260, "End."}};
    giveReadingTime(b, 260, false);
    TEST(b[0].start == 0 && b[1].end == 260 && parse(encode(b)) == b);
}

void segments() {
    auto t = speechSections("VAD segment 0: start = 1.00, end = 2.45 (duration: 1.45)\n"
                            "VAD segment 1: start = 3.03, end = 5.00 (duration: 1.97)\n"
                            "VAD segment 2: start = 14.29, end = 15.55 (duration: 1.26)\n"
                            "VAD segment 3: start = 16.30, end = 19.60 (duration: 3.30)\n",
                            19500);
    TEST(t.size() == 2);
    if (t.size() == 2) {
        TEST(t[0].start == 1000 && t[0].end == 5000);
        TEST(t[1].start == 14290 && t[1].end == 19500);
    }
    TEST(speechSections("", 1000).empty());
    TEST(speechSections("VAD segment 0: start = 3500000.1, end = 405.9\n", 900000).empty());
    TEST(speechSections("VAD segment 0: start = .25, end = 4.12\n", 6000).empty());
    TEST(speechSections("VAD segment 0: start = 0.050, end = 0.342\n", 6000).size() == 1);
    TEST(fromWhisper(R"({"result":{"language":"en"},"transcription":[
        {"offsets":{"from":1000,"to":1200},"text":" first"},
        {"offsets":{"from":1,"to":50},"text":" late"}]})",
                     "", 2300)
             .cues.empty());
    TEST(speechSections("VAD segment 0: start = 9999, end = 0.1\n", 4500).empty());
    TEST(speechSections("VAD segment 0: start = 1.20, end = 3.4\n", -5).empty());
    Track a{{0, 1000, "North"}, {1000, 2000, "South"}, {2300, 3110, "West"}};
    const auto orig = a;
    TEST(!replaceText(a, R"({"10":"A","11":"A","12":"A"})"));
    TEST(!replaceText(a, R"({"10":"A","11":"B","13":"C"})"));
    TEST(!replaceText(a, R"({"10":"A","11":"B","12":0})"));
    TEST(!replaceText(a, R"({"10":"A","11":"","12":"C"})"));
    TEST(a == orig);
    TEST(replaceText(a, R"({"11":"Sud","10":"Nord","12":"Ouest"})"));
    TEST(a[0].text == "Nord" && a[1].text == "Sud" && a[2].text == "Ouest");
}
void translation() {
    const Track original{{150, 750, "Blue"}, {1200, 2100, "Yellow"}};
    auto t = original;
    for (auto bad : {"", "not a list", "[]", "[1,2]", "[\"A\"]", "[\"A\",\"B\",\"C\"]", "[\"A\",\"\"]", "[\"A\",\"\\u0000\"]",
                     "[\"hey\",null]", "[] extra", "[\"hey\",\"\\n\"]"}) {
        TEST(!replaceText(t, bad));
        TEST(t == original);
    }
    TEST(replaceText(t, R"({"10":" Bleu  ", "11":" Jaune "})"));
    TEST(t[0].text == "Bleu" && t[1].text == "Jaune");
    for (int i = 0; i < 2; ++i) TEST(t[i].start == original[i].start && t[i].end == original[i].end);
}
} // namespace
int main() {
    timing();
    segments();
    recovery();
    wordTiming();
    badInput();
    cache();
    translation();
    if (!failures) std::puts("subtitle timing, cache and translation passed");
    return failures ? 1 : 0;
}
