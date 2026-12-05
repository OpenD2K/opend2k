#ifndef JOIN_HPP
#define JOIN_HPP

#include <string_view>
#include <array>

template <std::size_t N>
struct FIXSTR {
    char data[N + 1]{};
    constexpr FIXSTR(const char (&s)[N + 1]) {
        for (std::size_t i = 0; i < N; ++i) data[i] = s[i];
    }
    constexpr FIXSTR(std::string_view sv) {
        for (std::size_t i = 0; i < N; ++i) data[i] = sv[i];
    }
};

template <std::size_t N>
FIXSTR(const char (&)[N]) -> FIXSTR<N - 1>;

template <std::size_t... Ns>
constexpr auto join(const FIXSTR<Ns>&... parts) {
    std::array<char, (Ns + ... + 0) + 1> out{};
    std::size_t pos = 0;
    (([&] {
         for (std::size_t i = 0; i < Ns; ++i) out[pos++] = parts.data[i];
     }()), ...);
    return out;
}

#endif // JOIN_HPP
