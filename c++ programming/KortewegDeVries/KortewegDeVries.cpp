#include <iostream>
#include <vector>
#include <cmath>
#include <fstream>
#include <chrono>
#include <iomanip>
#include <algorithm>

using namespace std;

int main()
{
    // Физические параметры задачи
    const double g = 9.81;                  // Ускорение свободного падения, м/с^2
    const double h0 = 1.0;                  // Глубина жидкости, м
    const double C0 = sqrt(g * h0);          // Скорость длинной волны, м/с

    // Расчетная область
    const double L = 10.0;                   // x принадлежит [0; 10], м
    const double t_end = 20.0;               // t принадлежит [0; 20], с

    // Значение eta внутри области
    const double eta0 = 0.01;                // м

    // Расчетная сетка
    const double dx = 0.05;                  // Шаг по координате, м
    const double dt = 0.00001;               // Шаг по времени, с

    // Для Python сохраняем состояние через каждые 0.05 с
    const double save_interval = 0.05;

    const int N = static_cast<int>(round(L / dx));
    const int time_steps =
        static_cast<int>(round(t_end / dt));

    const int save_every =
        static_cast<int>(round(save_interval / dt));

    // Координаты узлов
    vector<double> x(N + 1);

    // Три временных слоя:
    // eta_prev = k - 1
    // eta_curr = k
    // eta_next = k + 1
    vector<double> eta_prev(N + 1);
    vector<double> eta_curr(N + 1);
    vector<double> eta_next(N + 1);

    // Заполняем координаты
    for (int i = 0; i <= N; i++)
    {
        x[i] = i * dx;
    }

    // Начальное условие:
    // внутри области уровень eta = 0.01 м
    for (int i = 0; i <= N; i++)
    {
        eta_prev[i] = eta0;
    }

    // В самих точках стенок eta = 0.
    // Именно здесь появляется скачок 0 -> 0.01.
    eta_prev[0] = 0.0;
    eta_prev[N] = 0.0;

    // Соседние со стенками точки имеют уровень 0.01 м
    eta_prev[1] = eta0;
    eta_prev[N - 1] = eta0;

    // Создаем файл для Python
    ofstream history("history.csv");

    if (!history.is_open())
    {
        cerr << "Error: cannot create history.csv" << endl;
        return 1;
    }

    history << fixed << setprecision(10);
    history << "time,x,eta\n";

    // Сохраняем начальный слой t = 0
    for (int i = 0; i <= N; i++)
    {
        history
            << 0.0 << ","
            << x[i] << ","
            << eta_prev[i] << "\n";
    }

    // Начинаем измерять время вычислений
    auto start = chrono::high_resolution_clock::now();

    // ------------------------------------------------------------
    // Первый временной слой
    // ------------------------------------------------------------
    //
    // Основная схема использует три слоя:
    //
    // k - 1, k, k + 1
    //
    // Но в начале у нас имеется только слой t = 0.
    // Поэтому слой t = dt сначала рассчитываем обычным явным шагом.
    // ------------------------------------------------------------

    eta_curr = eta_prev;

    // Граничные условия
    eta_curr[0] = 0.0;
    eta_curr[1] = eta0;

    eta_curr[N - 1] = eta0;
    eta_curr[N] = 0.0;

    for (int i = 2; i <= N - 2; i++)
    {
        // Для нелинейного члена используем среднее значение eta
        // в трех соседних точках. Это классический подход схемы
        // Забуски-Крускала для уравнения Кортевега-де Фриза.
        double eta_average =
            (eta_prev[i - 1]
                + eta_prev[i]
                + eta_prev[i + 1]) / 3.0;

        // Первая производная по координате
        double eta_x =
            (eta_prev[i + 1] - eta_prev[i - 1]) /
            (2.0 * dx);

        // Третья производная по координате
        double eta_xxx =
            (eta_prev[i + 2]
                - 2.0 * eta_prev[i + 1]
                + 2.0 * eta_prev[i - 1]
                - eta_prev[i - 2]) /
            (2.0 * dx * dx * dx);

        // Первый явный шаг по времени
        eta_curr[i] =
            eta_prev[i]

            - dt * C0
            * (1.0 + 3.0 * eta_average / (2.0 * h0))
            * eta_x

            - dt
            * (C0 * h0 * h0 / 6.0)
            * eta_xxx;
    }

    // ------------------------------------------------------------
    // Основное численное интегрирование
    // ------------------------------------------------------------

    for (int step = 1; step < time_steps; step++)
    {
        // Граничные условия:
        //
        // в точках x = 0 и x = L:
        // eta = 0
        //
        // в соседних точках:
        // eta = 0.01

        eta_next[0] = 0.0;
        eta_next[1] = eta0;

        eta_next[N - 1] = eta0;
        eta_next[N] = 0.0;

        // Рассчитываем внутренние точки
        for (int i = 2; i <= N - 2; i++)
        {
            // Усредненное значение eta для нелинейного члена
            double eta_average =
                (eta_curr[i - 1]
                    + eta_curr[i]
                    + eta_curr[i + 1]) / 3.0;

            // Первая производная
            double eta_x =
                (eta_curr[i + 1] - eta_curr[i - 1]) /
                (2.0 * dx);

            // Третья производная
            double eta_xxx =
                (eta_curr[i + 2]
                    - 2.0 * eta_curr[i + 1]
                    + 2.0 * eta_curr[i - 1]
                    - eta_curr[i - 2]) /
                (2.0 * dx * dx * dx);

            // Явная трехслойная разностная схема
            //
            // eta^(k+1) =
            // eta^(k-1) - 2*dt*(пространственная часть)

            eta_next[i] =
                eta_prev[i]

                - 2.0 * dt * C0
                * (1.0 + 3.0 * eta_average / (2.0 * h0))
                * eta_x

                - 2.0 * dt
                * (C0 * h0 * h0 / 6.0)
                * eta_xxx;
        }

        // Проверяем, что расчет не разошелся
        bool solution_is_valid = true;

        for (int i = 0; i <= N; i++)
        {
            if (!isfinite(eta_next[i]))
            {
                solution_is_valid = false;
                break;
            }
        }

        if (!solution_is_valid)
        {
            cerr << "Numerical instability at step "
                << step << endl;

            history.close();
            return 1;
        }

        // Сдвигаем временные слои:
        //
        // prev <- curr
        // curr <- next

        eta_prev.swap(eta_curr);
        eta_curr.swap(eta_next);

        double current_time =
            (step + 1) * dt;

        // Сохраняем данные для графика
        if ((step + 1) % save_every == 0)
        {
            for (int i = 0; i <= N; i++)
            {
                history
                    << current_time << ","
                    << x[i] << ","
                    << eta_curr[i] << "\n";
            }
        }

        // Раз в одну секунду показываем,
        // как проходит интегрирование
        int print_every =
            static_cast<int>(round(1.0 / dt));

        if ((step + 1) % print_every == 0)
        {
            double eta_min =
                *min_element(
                    eta_curr.begin(),
                    eta_curr.end()
                );

            double eta_max =
                *max_element(
                    eta_curr.begin(),
                    eta_curr.end()
                );

            cout
                << "t = "
                << fixed << setprecision(2)
                << current_time
                << " s"

                << "    eta_min = "
                << setprecision(6)
                << eta_min

                << "    eta_max = "
                << eta_max

                << endl;
        }
    }

    // Останавливаем таймер
    auto finish =
        chrono::high_resolution_clock::now();

    chrono::duration<double> execution_time =
        finish - start;

    history.close();

    // Итоговая информация
    cout << endl;

    cout
        << "Sequential Korteweg-de Vries calculation"
        << endl;

    cout << endl;

    cout << "h0 = "
        << h0 << " m" << endl;

    cout << "C0 = "
        << C0 << " m/s" << endl;

    cout << "L = "
        << L << " m" << endl;

    cout << "dx = "
        << dx << " m" << endl;

    cout << "dt = "
        << dt << " s" << endl;

    cout << "t_end = "
        << t_end << " s" << endl;

    cout << "Intervals = "
        << N << endl;

    cout << "Nodes = "
        << N + 1 << endl;

    cout << "Time steps = "
        << time_steps << endl;

    cout << endl;

    cout << "Execution time = "
        << execution_time.count()
        << " s" << endl;

    cout << endl;

    cout << "history.csv was created."
        << endl;

    return 0;
}