
#include <iostream>
#include <iomanip>
#include <cmath>
#include <chrono>

// Исходные данные задачи и параметры численного метода
constexpr double PI = 3.14159265358979323846;
constexpr double TAU0 = 0.3;
constexpr double L0 = 133000.0;
constexpr double LAMBDA = 500.0;
constexpr double TARGET = 5500.0;
constexpr double EPS = 1e-10;
constexpr int N = 4096;

// Вычисление средней яркости небосвода
double brightness(double h, double K)
{
    if (h <= 0.0)
        return 0.0;

    double s = std::sin(h);

    return K * s * (1.0 - std::exp(-TAU0 / s));
}

int main()
{
    // Вычисление постоянных коэффициентов
    double ratio = 550.0 / LAMBDA;
    double tauA = 0.1 * std::pow(ratio, 4)
        + (TAU0 - 0.1) * ratio;

    double C = 0.5 * (1.0 + tauA);
    double K = C * L0 / PI;

    // Начальные границы интервала поиска
    double a = 0.0;
    double b = PI / 2.0;

    int iterations = 0;

    // Проверка наличия корня на заданном интервале
    if (brightness(a, K) >= TARGET ||
        brightness(b, K) < TARGET)
    {
        std::cerr << "Invalid search interval.\n";
        return 1;
    }

    auto start = std::chrono::steady_clock::now();

    // Уточнение интервала до достижения заданной точности
    while (b - a > EPS)
    {
        double step = (b - a) / N;
        int first = N + 1;

        // Последовательное вычисление значений функции в узлах сетки
        for (int j = 1; j <= N; ++j)
        {
            double h = (j == N) ? b : a + j * step;
            double F = brightness(h, K) - TARGET;

            // Поиск первого узла с неотрицательным значением функции
            if (F >= 0.0 && j < first)
                first = j;
        }

        if (first == N + 1)
        {
            std::cerr << "Root was not found.\n";
            return 1;
        }

        // Вычисление новых границ интервала
        double newA = a + (first - 1) * step;
        double newB = (first == N) ? b : a + first * step;

        a = newA;
        b = newB;

        ++iterations;
    }

    // Приближённое значение корня
    double h = (a + b) / 2.0;

    auto end = std::chrono::steady_clock::now();

    double elapsed =
        std::chrono::duration<double>(end - start).count();

    // Вычисление итоговых характеристик
    double hDegrees = h * 180.0 / PI;
    double L = brightness(h, K);
    double residual = std::abs(L - TARGET);

    // Вывод результатов
    std::cout << std::fixed << std::setprecision(12);

    std::cout << "Sequential version\n\n";
    std::cout << "Tau A = " << tauA << '\n';
    std::cout << "C = " << C << '\n';
    std::cout << "K = " << K << '\n';
    std::cout << "h (rad) = " << h << '\n';
    std::cout << "h (deg) = " << hDegrees << '\n';
    std::cout << "L = " << L << " cd/m^2\n";
    std::cout << "Residual = " << residual << '\n';
    std::cout << "Iterations = " << iterations << '\n';
    std::cout << "Execution time = " << elapsed << " s\n";

    return 0;
}