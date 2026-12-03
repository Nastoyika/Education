
#include <iostream>
#include <iomanip>
#include <cmath>
#include <mpi.h>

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

int main(int argc, char* argv[])
{
    // Инициализация MPI
    MPI_Init(&argc, &argv);

    int rank;
    int size;

    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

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
        if (rank == 0)
            std::cerr << "Invalid search interval.\n";

        MPI_Finalize();
        return 1;
    }

    // Распределение непрерывных блоков узлов между процессами
    int jStart = static_cast<int>(
        static_cast<long long>(rank) * N / size) + 1;

    int jEnd = static_cast<int>(
        static_cast<long long>(rank + 1) * N / size);

    // Синхронизация процессов перед измерением времени
    MPI_Barrier(MPI_COMM_WORLD);

    double start = MPI_Wtime();

    // Уточнение интервала до достижения заданной точности
    while (b - a > EPS)
    {
        double step = (b - a) / N;

        int localFirst = N + 1;
        int globalFirst = N + 1;

        // Вычисление значений функции в локальном блоке узлов
        for (int j = jStart; j <= jEnd; ++j)
        {
            double h = (j == N) ? b : a + j * step;
            double F = brightness(h, K) - TARGET;

            if (F >= 0.0 && j < localFirst)
                localFirst = j;
        }

        // Определение минимального индекса среди всех процессов
        MPI_Allreduce(
            &localFirst,
            &globalFirst,
            1,
            MPI_INT,
            MPI_MIN,
            MPI_COMM_WORLD
        );

        if (globalFirst == N + 1)
        {
            if (rank == 0)
                std::cerr << "Root was not found.\n";

            MPI_Finalize();
            return 1;
        }

        // Обновление границ интервала на каждом процессе
        double newA = a + (globalFirst - 1) * step;
        double newB = (globalFirst == N)
            ? b : a + globalFirst * step;

        a = newA;
        b = newB;

        ++iterations;
    }

    // Приближённое значение корня
    double h = (a + b) / 2.0;

    double end = MPI_Wtime();
    double localElapsed = end - start;
    double elapsed = 0.0;

    // Определение максимального времени выполнения среди процессов
    MPI_Reduce(
        &localElapsed,
        &elapsed,
        1,
        MPI_DOUBLE,
        MPI_MAX,
        0,
        MPI_COMM_WORLD
    );

    // Вывод результатов только нулевым процессом
    if (rank == 0)
    {
        double hDegrees = h * 180.0 / PI;
        double L = brightness(h, K);
        double residual = std::abs(L - TARGET);

        std::cout << std::fixed << std::setprecision(12);

        std::cout << "MPI version\n\n";
        std::cout << "Processes = " << size << '\n';
        std::cout << "Tau A = " << tauA << '\n';
        std::cout << "C = " << C << '\n';
        std::cout << "K = " << K << '\n';
        std::cout << "h (rad) = " << h << '\n';
        std::cout << "h (deg) = " << hDegrees << '\n';
        std::cout << "L = " << L << " cd/m^2\n";
        std::cout << "Residual = " << residual << '\n';
        std::cout << "Iterations = " << iterations << '\n';
        std::cout << "Execution time = " << elapsed << " s\n";
    }

    // Завершение работы MPI
    MPI_Finalize();

    return 0;
}
