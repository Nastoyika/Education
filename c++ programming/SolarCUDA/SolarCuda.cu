
#include <iostream>
#include <iomanip>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <cuda_runtime.h>

// Исходные данные задачи и параметры численного метода
constexpr double PI = 3.14159265358979323846;
constexpr double TAU0 = 0.3;
constexpr double L0 = 133000.0;
constexpr double LAMBDA = 500.0;
constexpr double TARGET = 5500.0;
constexpr double EPS = 1e-10;
constexpr int N = 4096;
constexpr int THREADS = 256;

// Проверка ошибок выполнения операций CUDA
void checkCuda(cudaError_t error)
{
    if (error != cudaSuccess)
    {
        std::cerr << "CUDA error: "
            << cudaGetErrorString(error) << '\n';

        std::exit(EXIT_FAILURE);
    }
}

// Вычисление средней яркости небосвода на CPU и GPU
__host__ __device__
double brightness(double h, double K)
{
    if (h <= 0.0)
        return 0.0;

    double s = sin(h);

    return K * s * (1.0 - exp(-TAU0 / s));
}

// Ядро параллельного вычисления значений функции
__global__
void findFirstKernel(double a, double b, double step,
    double K, int* globalFirst)
{
    // Разделяемая память для поиска минимума внутри блока
    __shared__ int localIndices[THREADS];

    int tid = threadIdx.x;
    int j = blockIdx.x * blockDim.x + tid + 1;

    int candidate = N + 1;

    // Вычисление значения функции в узле текущего потока
    if (j <= N)
    {
        double h = (j == N) ? b : a + j * step;
        double F = brightness(h, K) - TARGET;

        if (F >= 0.0)
            candidate = j;
    }

    localIndices[tid] = candidate;

    __syncthreads();

    // Параллельная редукция для поиска минимального индекса в блоке
    for (int stride = blockDim.x / 2;
        stride > 0;
        stride /= 2)
    {
        if (tid < stride)
        {
            if (localIndices[tid + stride] < localIndices[tid])
            {
                localIndices[tid] =
                    localIndices[tid + stride];
            }
        }

        __syncthreads();
    }

    // Объединение минимальных индексов всех блоков
    if (tid == 0)
        atomicMin(globalFirst, localIndices[0]);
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

    // Определение количества блоков CUDA
    int blocks = (N + THREADS - 1) / THREADS;

    // Выделение памяти на видеокарте для минимального индекса
    int* d_first = nullptr;

    checkCuda(cudaMalloc(
        reinterpret_cast<void**>(&d_first),
        sizeof(int)
    ));

    checkCuda(cudaDeviceSynchronize());

    auto start = std::chrono::steady_clock::now();

    // Уточнение интервала до достижения заданной точности
    while (b - a > EPS)
    {
        double step = (b - a) / N;

        int first = N + 1;

        // Передача начального значения индекса с CPU на GPU
        checkCuda(cudaMemcpy(
            d_first,
            &first,
            sizeof(int),
            cudaMemcpyHostToDevice
        ));

        // Параллельное вычисление значений функции на GPU
        findFirstKernel << <blocks, THREADS >> > (
            a, b, step, K, d_first
            );

        checkCuda(cudaGetLastError());

        // Получение минимального индекса с видеокарты
        checkCuda(cudaMemcpy(
            &first,
            d_first,
            sizeof(int),
            cudaMemcpyDeviceToHost
        ));

        if (first == N + 1)
        {
            std::cerr << "Root was not found.\n";

            checkCuda(cudaFree(d_first));
            return 1;
        }

        // Обновление границ интервала на CPU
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

    // Освобождение памяти видеокарты
    checkCuda(cudaFree(d_first));

    // Вычисление итоговых характеристик
    double hDegrees = h * 180.0 / PI;
    double L = brightness(h, K);
    double residual = std::abs(L - TARGET);

    // Вывод результатов
    std::cout << std::fixed << std::setprecision(12);

    std::cout << "CUDA version\n\n";
    std::cout << "Blocks = " << blocks << '\n';
    std::cout << "Threads per block = " << THREADS << '\n';
    std::cout << "Total threads = " << blocks * THREADS << '\n';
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
