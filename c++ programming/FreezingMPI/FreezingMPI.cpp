
#include <mpi.h>
#include <iostream>
#include <vector>
#include <cmath>
#include <iomanip>
#include <algorithm>

// Исходные данные беру из условия задачи
constexpr double Lenght = 0.01;            // Длина области промерзания в метрах
constexpr double T_ice = -10.0;            // Температура охлаждаемой границы слева
constexpr double T_water = 10.0;           // Начальная температура воды
constexpr double A_ice = 8.2e-6;           // Температуропроводность льда, м^2/с
constexpr double A_water = 1.0e-6;         // Температуропроводность воды, м^2/с
constexpr double Lambda_ice = 15.5;        // Теплопроводность льда по условию
constexpr double Lambda_water = 4.19;      // Теплопроводность воды по условию
constexpr double Melt_heat = 3.3e5;        // Скрытая теплота плавления, Дж/кг
constexpr double Density_water = 1000.0;   // Плотность воды, кг/м^3

// Сетку беру из последовательной программы, где уже проверяла условие устойчивости
constexpr int h_segment = 24;              // Число промежутков между узлами сетки
constexpr int N_section = h_segment - 1;   // Число внутренних узлов, которые распределяем между процессами
constexpr double Tau = 0.01;               // Временной шаг, с
constexpr double q = Lenght / h_segment;   // Пространственный шаг, м
constexpr int MAX_STEPS = 2000000;         // Ограничение на число шагов

struct Section {
    int firstNode;    // Первый узел участка в общей нумерации
    int lastNode;     // Последний узел участка в общей нумерации
    int count;        // Количество внутренних узлов у процесса
    double x_begin;   // Левая координата участка
    double x_end;     // Правая координата участка
};

// Делю внутренние узлы почти поровну, а лишние узлы отдаю первым процессам
std::vector<Section> divideArea(int size) {

    const int base = N_section / size;
    const int remainder = N_section % size;

    std::vector<Section> sections;

    int nextNode = 1; // Нулевой узел не распределяю, потому что там задана температура охлаждения

    for (int p = 0; p < size; ++p) {

        int count = base + (p < remainder ? 1 : 0);

        int first = nextNode;
        int last = first + count - 1;

        double start = (p == 0)
            ? 0.0
            : (first - 0.5) * q;

        double finish = (p == size - 1)
            ? Lenght
            : (last + 0.5) * q;

        // Сохраняю номера узлов, их количество и координаты участка
        sections.push_back({
            first, last, count, start, finish
            });

        nextNode = last + 1;
    }

    return sections;
}

// Перевожу координату фронта в ближайший внутренний узел сетки
int frontNodeIndex(double xi) {

    int index = static_cast<int>(
        std::floor(xi / q + 0.5)
        );

    return std::clamp(index, 1, N_section);
}

// По номеру узла определяю root, то есть процесс, которому принадлежит граница промерзания
int findRoot(
    int frontNode,
    const std::vector<Section>& sections
) {

    for (int p = 0; p < static_cast<int>(sections.size()); ++p) {

        if (frontNode >= sections[p].firstNode &&
            frontNode <= sections[p].lastNode) {

            return p;
        }
    }

    return -1;
}

// Обмениваюсь только крайними температурами, чтобы не пересылать целиком весь массив
void exchangeNeighbors(
    std::vector<double>& T,
    int count,
    int rank,
    int size
) {

    int left = (rank == 0)
        ? MPI_PROC_NULL : rank - 1;

    int right = (rank == size - 1)
        ? MPI_PROC_NULL : rank + 1;

    // Отправляю первый свой узел влево, а в конце массива получаю температуру справа
    MPI_Sendrecv(
        &T[1], 1, MPI_DOUBLE, left, 101,
        &T[count + 1], 1, MPI_DOUBLE, right, 101,
        MPI_COMM_WORLD, MPI_STATUS_IGNORE
    );

    // Отправляю последний свой узел вправо, а в начале массива получаю температуру слева
    MPI_Sendrecv(
        &T[count], 1, MPI_DOUBLE, right, 102,
        &T[0], 1, MPI_DOUBLE, left, 102,
        MPI_COMM_WORLD, MPI_STATUS_IGNORE
    );
}

// Печатаю состояние участков относительно процесса, где сейчас находится фронт
void printPhases(int root, int size) {

    std::cout << "Process states: ";

    for (int p = 0; p < size; ++p) {

        if (p < root) {
            std::cout << "P" << p << "=ice  ";
        }
        else if (p > root) {
            std::cout << "P" << p << "=water  ";
        }
        else {
            std::cout << "P" << p << "=front  ";
        }
    }

    std::cout << '\n';
}

int main(int argc, char* argv[]) {

    MPI_Init(&argc, &argv);

    int rank = 0; // Номер текущего процесса
    int size = 1; // Количество процессов, это не физическая длина области Lenght

    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    // Процессов не должно быть больше, чем внутренних расчётных узлов
    if (size > N_section) {

        if (rank == 0) {
            std::cerr << "Too many MPI processes!\n";
        }

        MPI_Finalize();
        return 1;
    }

    // Проверяю условие устойчивости для льда и воды перед расчётом
    const double r_ice = A_ice * Tau / (q * q);
    const double r_water = A_water * Tau / (q * q);

    if (r_ice >= 0.5 || r_water >= 0.5) {

        if (rank == 0) {
            std::cerr << "Unstable grid!\n";
        }

        MPI_Finalize();
        return 1;
    }

    // Распределяю узлы между процессами
    std::vector<Section> sections = divideArea(size);

    const Section& mySection = sections[rank];

    const int localCount = mySection.count;
    const int firstNode = mySection.firstNode;

    // Храню только свои узлы и по одной дополнительной точке для обмена с каждым соседом
    std::vector<double> T(localCount + 2, T_water);
    std::vector<double> T_new(localCount + 2, T_water);

    // На левой границе -10 градусов, а в первом внутреннем узле ставлю начальный фронт с температурой 0
    if (rank == 0) {
        T[0] = T_ice;
        T[1] = 0.0;
    }

    // Правая граница теплоизолирована, поэтому температура равна соседней
    if (rank == size - 1) {
        T[localCount + 1] = T[localCount];
    }

    // Получаю начальные температуры соседних процессов
    exchangeNeighbors(T, localCount, rank, size);

    double xi = q; // Начинаю с первого внутреннего узла, так как нулевой уже охлаждается
    double time = 0.0;

    int steps = 0;
    int root = findRoot(frontNodeIndex(xi), sections);

    int localBacksteps = 0; // Здесь считаю, сколько раз расчёт пытался сдвинуть фронт назад

    bool finished = false;
    bool numericalError = false;

    // Начальную информацию печатает только нулевой процесс
    if (rank == 0) {

        std::cout << std::fixed << std::setprecision(9);

        std::cout << "=== MPI FREEZING ===\n";
        std::cout << "Processes: " << size << '\n';
        std::cout << "h_segment = " << h_segment << '\n';
        std::cout << "N_section = " << N_section << '\n';
        std::cout << "q = " << q << " m\n";
        std::cout << "Tau = " << Tau << " s\n";
        std::cout << "r_ice = " << r_ice << '\n';
        std::cout << "r_water = " << r_water << "\n\n";

        std::cout << "=== SECTIONS ===\n";

        for (int p = 0; p < size; ++p) {

            const Section& s = sections[p];

            std::cout
                << "P" << p
                << ": nodes " << s.firstNode
                << ".." << s.lastNode
                << ", count=" << s.count
                << ", x_begin=" << s.x_begin
                << ", x_end=" << s.x_end << " m\n";
        }

        std::cout << "\nInitial front:\n";
        std::cout << "xi = " << xi << " m\n";
        std::cout << "root = " << root << '\n';

        printPhases(root, size);
    }

    // Дожидаюсь готовности всех процессов, а затем начинаю измерение времени
    MPI_Barrier(MPI_COMM_WORLD);

    double start = MPI_Wtime();

    // Коэффициент для расчёта положения границы по условию Стефана
    const double frontFactor =
        Tau / (Melt_heat * Density_water * q);

    // Основной цикл выполняю до полного промерзания или достижения предела шагов
    while (steps < MAX_STEPS) {

        // Определяю текущий узел фронта и запоминаю его процесс
        const int frontNode = frontNodeIndex(xi);
        const int oldRoot = root;

        double nextXi = xi;
        int nextRoot = root;

        // Новую координату считает только тот процесс, которому сейчас принадлежит фронт
        if (rank == oldRoot) {

            // Перевожу глобальный номер фронта в локальный индекс массива
            int localFront = frontNode - firstNode + 1;

            // Беру температуру слева от фронта и справа от него
            double leftTemperature = T[localFront - 1];
            double rightTemperature = T[localFront + 1];

            // Получаю предварительное положение фронта по разностной формуле
            nextXi = xi - frontFactor * (
                Lambda_ice * leftTemperature +
                Lambda_water * rightTemperature
                );

            // Если расчёт сдвинул границу назад, оставляю её на месте, так как моделирую только промерзание
            if (std::isfinite(nextXi) && nextXi < xi) {

                nextXi = xi;

                // Считаю исправленные обратные шаги, чтобы при необходимости проверить поведение схемы
                ++localBacksteps;
            }

            // Сначала исправляю координату, а только затем определяю процесс нового фронта
            if (std::isfinite(nextXi) && nextXi < Lenght) {

                int nextFrontNode = frontNodeIndex(nextXi);

                nextRoot = findRoot(
                    nextFrontNode, sections
                );
            }
        }

        // Текущий root передаёт всем процессам новое положение границы
        MPI_Bcast(
            &nextXi, 1, MPI_DOUBLE,
            oldRoot, MPI_COMM_WORLD
        );

        // Также сообщаю каждому процессу, кто теперь является новым root
        MPI_Bcast(
            &nextRoot, 1, MPI_INT,
            oldRoot, MPI_COMM_WORLD
        );

        // Останавливаюсь, если вместо координаты получилось некорректное число
        if (!std::isfinite(nextXi)) {
            numericalError = true;
            break;
        }

        ++steps;

        // Если фронт дошёл до правого края, вычисляю время полного промерзания
        if (nextXi >= Lenght) {

            // Интерполяцией уточняю момент пересечения правой границы между двумя временными шагами
            double fraction =
                (Lenght - xi) / (nextXi - xi);

            time += Tau * fraction;
            xi = Lenght;

            finished = true;
            break;
        }

        // Каждый процесс обновляет температуру только на своём участке
        for (int local = 1; local <= localCount; ++local) {

            // Нахожу глобальный номер узла, чтобы сравнить его с положением фронта
            int global = firstNode + local - 1;

            double r;

            if (rank < oldRoot) {

                // Мой участок левее root, поэтому он целиком относится ко льду
                r = r_ice;
            }
            else if (rank > oldRoot) {

                // Мой участок правее root, поэтому здесь ещё находится вода
                r = r_water;
            }
            else if (global < frontNode) {

                // Если я root, то для узлов левее границы использую коэффициент льда
                r = r_ice;
            }
            else if (global > frontNode) {

                // Для узлов правее границы использую коэффициент воды
                r = r_water;
            }
            else {

                // В самой точке перехода температура всегда равна нулю
                T_new[local] = 0.0;
                continue;
            }

            // Новую температуру нахожу через текущий узел и два соседних по явной разностной схеме
            T_new[local] = T[local] + r * (
                T[local - 1]
                - 2.0 * T[local]
                + T[local + 1]
                );
        }

        // Слева температура остаётся постоянной
        if (rank == 0) {
            T_new[0] = T_ice;
        }

        // Справа тепловой поток равен нулю, поэтому температура совпадает с соседней
        if (rank == size - 1) {
            T_new[localCount + 1] = T_new[localCount];
        }

        // Получаю обновлённые температуры соседних узлов для следующего временного шага
        exchangeNeighbors(
            T_new, localCount, rank, size
        );

        // Меняю массивы местами, чтобы на следующем шаге использовать уже новые температуры
        T.swap(T_new);

        // После исправления обратных шагов xi не уменьшается, поэтому root также не должен возвращаться назад
        xi = nextXi;
        root = nextRoot;

        time += Tau;

        // Показываю переход фронта к следующему процессу
        if (rank == 0 && root != oldRoot) {

            std::cout
                << "\nROOT CHANGED: "
                << oldRoot << " -> " << root << '\n';

            std::cout
                << "Time = " << time << " s\n"
                << "xi = " << xi << " m\n"
                << "Front node = " << frontNodeIndex(xi) << '\n';

            printPhases(root, size);
        }

        // Каждые 2000 шагов вывожу промежуточное положение границы
        if (rank == 0 && steps % 2000 == 0) {

            std::cout
                << "Progress: step=" << steps
                << ", t=" << time
                << ", xi=" << xi
                << ", root=" << root << '\n';
        }
    }

    // Измеряю время работы своего процесса
    double localElapsed = MPI_Wtime() - start;

    double maxElapsed = 0.0;
    int totalBacksteps = 0;

    // Беру максимальное время выполнения, потому что весь расчёт зависит от самого медленного процесса
    MPI_Reduce(
        &localElapsed, &maxElapsed,
        1, MPI_DOUBLE, MPI_MAX,
        0, MPI_COMM_WORLD
    );

    // Складываю количество предотвращённых обратных шагов у всех процессов
    MPI_Reduce(
        &localBacksteps, &totalBacksteps,
        1, MPI_INT, MPI_SUM,
        0, MPI_COMM_WORLD
    );

    // Итог выводит только нулевой процесс
    if (rank == 0) {

        std::cout << "\n=== RESULTS ===\n";

        if (finished) {
            std::cout << "Freezing completed!\n";
        }
        else if (numericalError) {
            std::cout << "Numerical error!\n";
        }
        else {
            std::cout << "Step limit reached!\n";
        }

        std::cout << "Freezing time = " << time << " s\n";
        std::cout << "Steps = " << steps << '\n';

        // Это диагностический счётчик срабатываний ограничения на обратное движение
        std::cout << "Backward steps prevented = "
            << totalBacksteps << '\n';

        std::cout << "Execution time = "
            << maxElapsed << " s\n";
    }

    MPI_Finalize();

    return finished ? 0 : 1;
}

// mpiexec -n 6 "C:\Users\Shawty\Desktop\Maga chPOKS\Semestr1\TechGSV\laba1\FreezingMPI\x64\Debug\FreezingMPI.exe"