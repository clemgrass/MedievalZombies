// Usa la biblioteca estándar de C++20 (std::format y un contenedor), que tiene que quedar dentro
// del .exe, y dice para qué sistema se compiló.

#include <cstdio>
#include <format>
#include <numeric>
#include <string>
#include <vector>

int main() {
#ifdef _WIN64
    const std::string system = "Windows, 64 bits";
#else
    const std::string system = "otro sistema";
#endif
    const std::vector<int> numbers = {1, 2, 3};
    const int sum = std::accumulate(numbers.begin(), numbers.end(), 0);
    std::puts(std::format("{}: 1 + 2 + 3 = {}", system, sum).c_str());
    return 0;
}
