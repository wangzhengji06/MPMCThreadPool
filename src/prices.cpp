#include <array>
#include <charconv>
#include <optional>
#include <print>
#include <span>
#include <string_view>

std::optional<double> parse_price(std::string_view text) {
    double value{0.0};
    const char *end{text.data() + text.size()};
    const std::from_chars_result result{std::from_chars(text.data(), end, value)};
    if (result.ec == std::errc{} && result.ptr == end && value > 0.0) {
        return value;
    } else {
        return std::nullopt;
    }
}

std::optional<double> average_price(std::span<const std::string_view> texts) {
    double sum{0.0};
    size_t count{0};
    for (auto text : texts) {
        auto val = parse_price(text);
        if (val.has_value()) {
            sum += val.value();
            ++count;
        }
    }
    if (count == 0) {
        return std::nullopt;
    }
    return sum / count;
}

int main() {
    const std::array<std::string_view, 6> prices{"101.25", "abc", "", "12x", "-3", "99.75"};

    for (auto text : prices) {
        auto price = parse_price(text);

        if (price.has_value()) {
            std::println("{} -> {:.2f}", text, price.value());
        } else {
            std::println("{} -> not a price", text);
        }
    }

    auto average = average_price(prices);

    if (average.has_value()) {
        std::println("average: {:.2f}", average.value());
    }

    const std::array<std::string_view, 2> invalid_prices{"abc", "-1"};

    auto invalid_average = average_price(invalid_prices);

    std::println("has_value: {}", invalid_average.has_value());
}
