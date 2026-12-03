#include <cuda_runtime.h>

#include <iostream>
#include <vector>
#include <cmath>
#include <fstream>
#include <chrono>
#include <iomanip>
#include <algorithm>
#include <cstdlib>
#include <utility>

using namespace std;


// Проверка ошибок CUDA
void checkCuda(cudaError_t error, const char* operation)
{
    if (error != cudaSuccess)
    {
        cerr << "CUDA error during "
            << operation
            << ": "
            << cudaGetErrorString(error)
            << endl;

        exit(EXIT_FAILURE);
    }
}


// Расчёт первого временного слоя
__global__ void firstStepKernel(
    const double* eta_prev,
    double* eta_curr,
    int N,
    double dx,
    double dt,
    double C0,
    double h0,
    double eta0)
{
    int i =
        blockIdx.x * blockDim.x
        + threadIdx.x;

    if (i > N)
        return;


    // Граничные условия
    if (i == 0 || i == N)
    {
        eta_curr[i] = 0.0;
        return;
    }

    if (i == 1 || i == N - 1)
    {
        eta_curr[i] = eta0;
        return;
    }


    // Усреднённое значение eta для нелинейного члена
    double eta_average =
        (
            eta_prev[i - 1]
            + eta_prev[i]
            + eta_prev[i + 1]
            ) / 3.0;


    // Первая производная по координате
    double eta_x =
        (
            eta_prev[i + 1]
            - eta_prev[i - 1]
            )
        / (2.0 * dx);


    // Третья производная по координате
    double eta_xxx =
        (
            eta_prev[i + 2]
            - 2.0 * eta_prev[i + 1]
            + 2.0 * eta_prev[i - 1]
            - eta_prev[i - 2]
            )
        / (2.0 * dx * dx * dx);


    // Первый явный шаг по времени
    eta_curr[i] =
        eta_prev[i]

        - dt * C0
        * (
            1.0
            + 3.0 * eta_average
            / (2.0 * h0)
            )
        * eta_x

        - dt
        * (C0 * h0 * h0 / 6.0)
        * eta_xxx;
}


// Расчёт следующего временного слоя
__global__ void leapfrogKernel(
    const double* eta_prev,
    const double* eta_curr,
    double* eta_next,
    int N,
    double dx,
    double dt,
    double C0,
    double h0,
    double eta0)
{
    int i =
        blockIdx.x * blockDim.x
        + threadIdx.x;

    if (i > N)
        return;


    // Граничные условия
    if (i == 0 || i == N)
    {
        eta_next[i] = 0.0;
        return;
    }

    if (i == 1 || i == N - 1)
    {
        eta_next[i] = eta0;
        return;
    }


    // Усреднённое значение eta
    double eta_average =
        (
            eta_curr[i - 1]
            + eta_curr[i]
            + eta_curr[i + 1]
            ) / 3.0;


    // Первая производная
    double eta_x =
        (
            eta_curr[i + 1]
            - eta_curr[i - 1]
            )
        / (2.0 * dx);


    // Третья производная
    double eta_xxx =
        (
            eta_curr[i + 2]
            - 2.0 * eta_curr[i + 1]
            + 2.0 * eta_curr[i - 1]
            - eta_curr[i - 2]
            )
        / (2.0 * dx * dx * dx);


    // Явная трёхслойная разностная схема
    eta_next[i] =
        eta_prev[i]

        - 2.0 * dt * C0
        * (
            1.0
            + 3.0 * eta_average
            / (2.0 * h0)
            )
        * eta_x

        - 2.0 * dt
        * (C0 * h0 * h0 / 6.0)
        * eta_xxx;
}


int main()
{
    // Физические параметры задачи
    const double g = 9.81;
    const double h0 = 1.0;
    const double C0 = sqrt(g * h0);


    // Расчётная область
    const double L = 10.0;
    const double t_end = 20.0;

    const double eta0 = 0.01;


    // Параметры расчётной сетки
    const double dx = 0.05;
    const double dt = 0.00001;

    const double save_interval = 0.05;


    // Количество интервалов и временных шагов
    const int N =
        static_cast<int>(
            round(L / dx)
            );

    const int time_steps =
        static_cast<int>(
            round(t_end / dt)
            );

    const int save_every =
        static_cast<int>(
            round(save_interval / dt)
            );


    // Проверка доступных CUDA-устройств
    int device_count = 0;

    checkCuda(
        cudaGetDeviceCount(&device_count),
        "cudaGetDeviceCount"
    );

    if (device_count == 0)
    {
        cerr << "CUDA-compatible GPU was not found."
            << endl;

        return 1;
    }


    // Получение информации о видеокарте
    cudaDeviceProp device_properties;

    checkCuda(
        cudaGetDeviceProperties(
            &device_properties,
            0
        ),
        "cudaGetDeviceProperties"
    );


    cout << "CUDA device: "
        << device_properties.name
        << endl;


    // Память на CPU
    vector<double> x(N + 1);
    vector<double> eta_host(N + 1);


    // Начальное условие
    for (int i = 0; i <= N; i++)
    {
        x[i] = i * dx;
        eta_host[i] = eta0;
    }


    // Нулевые значения непосредственно на стенках
    eta_host[0] = 0.0;
    eta_host[N] = 0.0;


    // Размер массива в байтах
    size_t bytes =
        (N + 1) * sizeof(double);


    // Указатели на память GPU
    double* d_eta_prev = nullptr;
    double* d_eta_curr = nullptr;
    double* d_eta_next = nullptr;


    // Выделение памяти на GPU
    checkCuda(
        cudaMalloc(
            &d_eta_prev,
            bytes
        ),
        "cudaMalloc d_eta_prev"
    );

    checkCuda(
        cudaMalloc(
            &d_eta_curr,
            bytes
        ),
        "cudaMalloc d_eta_curr"
    );

    checkCuda(
        cudaMalloc(
            &d_eta_next,
            bytes
        ),
        "cudaMalloc d_eta_next"
    );


    // Копирование начального слоя CPU -> GPU
    checkCuda(
        cudaMemcpy(
            d_eta_prev,
            eta_host.data(),
            bytes,
            cudaMemcpyHostToDevice
        ),
        "cudaMemcpy initial layer"
    );


    // Параметры запуска CUDA-ядер
    const int threads_per_block = 256;

    const int blocks =
        (
            N + 1
            + threads_per_block - 1
            )
        / threads_per_block;


    // Файл с временными слоями
    ofstream history("history.csv");

    if (!history.is_open())
    {
        cerr << "Cannot create history.csv"
            << endl;

        cudaFree(d_eta_prev);
        cudaFree(d_eta_curr);
        cudaFree(d_eta_next);

        return 1;
    }


    history
        << fixed
        << setprecision(10);

    history << "time,x,eta\n";


    // Сохранение начального состояния
    for (int i = 0; i <= N; i++)
    {
        history
            << 0.0 << ","
            << x[i] << ","
            << eta_host[i]
            << "\n";
    }


    // Таймер полного расчёта
    auto total_start =
        chrono::high_resolution_clock::now();


    // CUDA-таймер
    cudaEvent_t gpu_start;
    cudaEvent_t gpu_stop;

    checkCuda(
        cudaEventCreate(&gpu_start),
        "cudaEventCreate"
    );

    checkCuda(
        cudaEventCreate(&gpu_stop),
        "cudaEventCreate"
    );

    checkCuda(
        cudaEventRecord(gpu_start),
        "cudaEventRecord start"
    );


    // Расчёт первого временного слоя
    firstStepKernel << <blocks, threads_per_block >> > (
        d_eta_prev,
        d_eta_curr,
        N,
        dx,
        dt,
        C0,
        h0,
        eta0
        );

    checkCuda(
        cudaGetLastError(),
        "firstStepKernel"
    );


    // Основное интегрирование
    for (int step = 1;
        step < time_steps;
        step++)
    {
        leapfrogKernel << <
            blocks,
            threads_per_block
            >> > (
                d_eta_prev,
                d_eta_curr,
                d_eta_next,
                N,
                dx,
                dt,
                C0,
                h0,
                eta0
                );


        checkCuda(
            cudaGetLastError(),
            "leapfrogKernel"
        );


        // Сдвиг временных слоёв
        double* temp = d_eta_prev;

        d_eta_prev = d_eta_curr;
        d_eta_curr = d_eta_next;
        d_eta_next = temp;


        // Текущее модельное время
        double current_time =
            (step + 1) * dt;


        // Сохранение выбранных временных слоёв
        if (
            (step + 1) % save_every == 0
            )
        {
            checkCuda(
                cudaMemcpy(
                    eta_host.data(),
                    d_eta_curr,
                    bytes,
                    cudaMemcpyDeviceToHost
                ),
                "cudaMemcpy result"
            );


            for (int i = 0; i <= N; i++)
            {
                history
                    << current_time << ","
                    << x[i] << ","
                    << eta_host[i]
                    << "\n";
            }


            // Контроль диапазона решения раз в секунду
            int print_every =
                static_cast<int>(
                    round(1.0 / dt)
                    );

            if (
                (step + 1)
                % print_every == 0
                )
            {
                auto minimum =
                    min_element(
                        eta_host.begin(),
                        eta_host.end()
                    );

                auto maximum =
                    max_element(
                        eta_host.begin(),
                        eta_host.end()
                    );


                cout
                    << "t = "
                    << fixed
                    << setprecision(2)
                    << current_time
                    << " s"

                    << "    eta_min = "
                    << setprecision(6)
                    << *minimum

                    << "    eta_max = "
                    << *maximum

                    << endl;
            }
        }
    }


    // Окончание CUDA-таймера
    checkCuda(
        cudaEventRecord(gpu_stop),
        "cudaEventRecord stop"
    );

    checkCuda(
        cudaEventSynchronize(gpu_stop),
        "cudaEventSynchronize"
    );


    float gpu_time_ms = 0.0f;

    checkCuda(
        cudaEventElapsedTime(
            &gpu_time_ms,
            gpu_start,
            gpu_stop
        ),
        "cudaEventElapsedTime"
    );


    auto total_finish =
        chrono::high_resolution_clock::now();


    chrono::duration<double> total_time =
        total_finish - total_start;


    history.close();


    // Результаты расчёта
    cout << endl;

    cout
        << "Parallel CUDA Korteweg-de Vries calculation"
        << endl;

    cout << endl;

    cout << "h0 = "
        << h0
        << " m"
        << endl;

    cout << "C0 = "
        << C0
        << " m/s"
        << endl;

    cout << "L = "
        << L
        << " m"
        << endl;

    cout << "dx = "
        << dx
        << " m"
        << endl;

    cout << "dt = "
        << dt
        << " s"
        << endl;

    cout << "Nodes = "
        << N + 1
        << endl;

    cout << "Time steps = "
        << time_steps
        << endl;

    cout << "CUDA blocks = "
        << blocks
        << endl;

    cout << "Threads per block = "
        << threads_per_block
        << endl;

    cout << endl;

    cout << "GPU time = "
        << gpu_time_ms / 1000.0
        << " s"
        << endl;

    cout << "Total execution time = "
        << total_time.count()
        << " s"
        << endl;

    cout << endl;

    cout << "Results saved to history.csv"
        << endl;


    // Освобождение памяти GPU
    cudaFree(d_eta_prev);
    cudaFree(d_eta_curr);
    cudaFree(d_eta_next);


    // Освобождение CUDA-таймеров
    cudaEventDestroy(gpu_start);
    cudaEventDestroy(gpu_stop);


    return 0;
}