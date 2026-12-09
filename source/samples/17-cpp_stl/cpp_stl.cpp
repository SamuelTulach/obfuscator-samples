#include <algorithm>
#include <cstdint>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

class parse_error : public std::runtime_error
{
public:
    parse_error(const std::string& text, size_t position)
        : std::runtime_error("bad character '" + std::string(1, text[position]) + "' at " + std::to_string(position)),
          position_(position)
    {
    }

    size_t position() const { return position_; }

private:
    size_t position_;
};

class guard
{
public:
    explicit guard(std::vector<std::string>& log, std::string name) : log_(log), name_(std::move(name))
    {
        log_.push_back("+" + name_);
    }

    ~guard() { log_.push_back("-" + name_); }

private:
    std::vector<std::string>& log_;
    std::string name_;
};

static std::vector<uint32_t> make_values(uint32_t seed, size_t count)
{
    std::vector<uint32_t> values;
    values.reserve(count);
    uint32_t state = seed;
    for (size_t i = 0; i < count; i++)
    {
        state = state * 1664525u + 1013904223u;
        values.push_back((state >> 16) % 100);
    }
    return values;
}

static int parse_digits(const std::string& text)
{
    int value = 0;
    for (size_t i = 0; i < text.size(); i++)
    {
        if (text[i] < '0' || text[i] > '9')
            throw parse_error(text, i);
        value = value * 10 + (text[i] - '0');
    }
    return value;
}

static int parse_with_guards(const std::string& text, std::vector<std::string>& log)
{
    guard outer(log, "outer");
    try
    {
        guard inner(log, "inner");
        return parse_digits(text);
    }
    catch (const parse_error&)
    {
        log.push_back("rethrow");
        throw;
    }
}

static std::string join(const std::vector<std::string>& parts, const std::string& separator)
{
    std::string result;
    for (size_t i = 0; i < parts.size(); i++)
    {
        if (i != 0)
            result += separator;
        result += parts[i];
    }
    return result;
}

template <typename T>
static std::string join_numbers(const std::vector<T>& values)
{
    std::ostringstream out;
    for (size_t i = 0; i < values.size(); i++)
        out << (i != 0 ? " " : "") << values[i];
    return out.str();
}

int main(int argc, char** argv)
{
    uint32_t seed = 0;
    try
    {
        if (argc != 2)
            throw std::invalid_argument("missing seed");
        size_t used = 0;
        unsigned long value = std::stoul(argv[1], &used, 0);
        if (used != std::string(argv[1]).size() || value > 0xFFFFFFFFul)
            throw std::invalid_argument("bad seed");
        seed = static_cast<uint32_t>(value);
    }
    catch (const std::exception& e)
    {
        std::cout << "usage: 17-cpp_stl <seed> (" << e.what() << ")\n";
        return 1;
    }

    std::vector<uint32_t> values = make_values(seed, 12);
    std::cout << "values:   " << join_numbers(values) << "\n";

    std::vector<uint32_t> sorted = values;
    std::sort(sorted.begin(), sorted.end());
    sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
    std::cout << "unique:   " << join_numbers(sorted) << "\n";

    uint64_t sum = std::accumulate(values.begin(), values.end(), uint64_t{0});
    auto even = std::count_if(values.begin(), values.end(), [](uint32_t v) { return v % 2 == 0; });
    auto largest = std::max_element(values.begin(), values.end());
    std::cout << "sum " << sum << ", even " << even << ", max " << *largest << " at " << (largest - values.begin()) << "\n";

    static const char* const words[] = { "alpha", "beta", "gamma", "delta", "beta", "alpha", "omega" };
    std::map<std::string, int> counts;
    for (uint32_t v : values)
        counts[words[v % 7]]++;
    std::cout << "counts:  ";
    for (const auto& [word, count] : counts)
        std::cout << " " << word << "=" << count;
    std::cout << "\n";

    std::string text = "sample-" + std::to_string(seed % 1000) + "-text";
    std::string upper = text;
    std::transform(upper.begin(), upper.end(), upper.begin(), [](char c) { return static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c); });
    std::cout << "string:   " << upper << ", find '-' at " << text.find('-') << ", substr " << text.substr(0, 3) << "\n";

    std::vector<std::function<uint32_t(uint32_t)>> pipeline;
    uint32_t offset = seed % 17;
    pipeline.push_back([offset](uint32_t v) { return v + offset; });
    pipeline.push_back([](uint32_t v) { return v * 3; });
    pipeline.push_back([&sum](uint32_t v) { return v ^ static_cast<uint32_t>(sum); });
    uint32_t piped = seed;
    for (const auto& step : pipeline)
        piped = step(piped);
    std::cout << "pipeline: " << piped << "\n";

    auto shared = std::make_shared<std::vector<uint32_t>>(values);
    std::weak_ptr<std::vector<uint32_t>> weak = shared;
    {
        auto copy = shared;
        std::cout << "shared_ptr: use_count " << shared.use_count();
    }
    std::unique_ptr<std::string> owned = std::make_unique<std::string>(text);
    std::cout << " -> " << shared.use_count() << ", unique_ptr size " << owned->size();
    shared.reset();
    std::cout << ", weak expired " << (weak.expired() ? "yes" : "no") << "\n";

    std::vector<std::string> log;
    std::string inputs[] = { std::to_string(seed % 10000), "12x4" };
    for (const std::string& input : inputs)
    {
        try
        {
            int parsed = parse_with_guards(input, log);
            std::cout << "parse \"" << input << "\": " << parsed << "\n";
        }
        catch (const std::runtime_error& e)
        {
            const parse_error* pe = dynamic_cast<const parse_error*>(&e);
            std::cout << "parse \"" << input << "\": error " << e.what() << " (position " << (pe ? pe->position() : 0) << ")\n";
        }
    }
    std::cout << "guard log: " << join(log, " ") << "\n";

    size_t index = values.size() - 2 + seed % 4;
    try
    {
        uint32_t element = values.at(index);
        std::cout << "at(" << index << "): " << element << "\n";
    }
    catch (const std::out_of_range&)
    {
        std::cout << "at(" << index << "): out_of_range\n";
    }

    try
    {
        throw 42;
    }
    catch (...)
    {
        std::cout << "catch (...): caught\n";
    }

    return 0;
}
