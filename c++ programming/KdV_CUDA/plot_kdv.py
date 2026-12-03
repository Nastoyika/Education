import csv
from pathlib import Path

import numpy as np
import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation


# Файл history.csv должен лежать рядом с этим Python-файлом
CSV_PATH = Path(__file__).resolve().parent / "history.csv"


if not CSV_PATH.exists():
    raise FileNotFoundError(
        "Файл history.csv не найден.\n"
        f"Python ищет его здесь:\n{CSV_PATH}\n\n"
        "Сначала запусти C++ программу."
    )


# ----------------------------------------------------------------------
# Чтение результатов, рассчитанных программой на C++
# ----------------------------------------------------------------------

layers = {}

with CSV_PATH.open("r", encoding="utf-8", newline="") as file:
    reader = csv.DictReader(file)

    for row in reader:
        time = round(float(row["time"]), 10)
        x = float(row["x"])
        eta = float(row["eta"])

        if time not in layers:
            layers[time] = {
                "x": [],
                "eta": []
            }

        layers[time]["x"].append(x)
        layers[time]["eta"].append(eta)


times = sorted(layers.keys())


if not times:
    raise RuntimeError(
        "В history.csv нет временных слоев."
    )


print(f"Прочитан файл: {CSV_PATH}")
print(f"Количество временных слоев: {len(times)}")
print(f"Первый слой: t = {times[0]:.2f} с")
print(f"Последний слой: t = {times[-1]:.2f} с")


# ----------------------------------------------------------------------
# Сглаживание
# ----------------------------------------------------------------------
#
# В численном решении появляются очень короткие колебания:
#
#       /\/\/\/\/\/\/\
#
# Они связаны с дискретной расчетной сеткой.
#
# Для наглядного отображения используем взвешенное усреднение
# семи соседних точек.
#
# Центральная точка имеет наибольший вес.
#
# Это НЕ пересчитывает уравнение Кортевега-де Фриза.
# C++ остается единственной программой, которая решает задачу.
# Здесь только сглаживается графическое представление результата.
# ----------------------------------------------------------------------

def smooth_eta(values):
    values = np.asarray(values, dtype=float)

    # Веса:
    #
    # x[i-3] x[i-2] x[i-1] x[i] x[i+1] x[i+2] x[i+3]
    #    1      2      3     4      3      2      1
    #
    weights = np.array(
        [1, 2, 3, 4, 3, 2, 1],
        dtype=float
    )

    weights /= weights.sum()

    # Добавляем по краям копии крайних значений,
    # чтобы свертка не создавала искусственный провал около x = 0 и x = L
    padded = np.pad(
        values,
        pad_width=3,
        mode="edge"
    )

    smoothed = np.convolve(
        padded,
        weights,
        mode="valid"
    )

    # Самые крайние точки остаются такими,
    # какими их рассчитала программа C++
    smoothed[0] = values[0]
    smoothed[-1] = values[-1]

    return smoothed


# ----------------------------------------------------------------------
# Статический график нескольких моментов времени
# ----------------------------------------------------------------------

requested_times = [
    0.0,
    5.0,
    10.0,
    15.0,
    20.0
]


plt.figure(figsize=(12, 7))


for requested_time in requested_times:

    # Выбираем ближайший сохраненный временной слой
    nearest_time = min(
        times,
        key=lambda t: abs(t - requested_time)
    )

    x = np.asarray(
        layers[nearest_time]["x"]
    )

    eta_raw = np.asarray(
        layers[nearest_time]["eta"]
    )

    # Сглаживаем только отображаемые значения
    eta_smooth = smooth_eta(eta_raw)

    plt.plot(
        x,
        eta_smooth,
        linewidth=2,
        label=f"t = {nearest_time:.1f} с"
    )


plt.xlabel("x, м")
plt.ylabel("η, м")

plt.title(
    "Интегрирование уравнения Кортевега — де Фриза"
)

plt.grid(True)
plt.legend()

plt.tight_layout()


static_plot_path = (
    CSV_PATH.parent / "kdv_layers_smooth.png"
)

plt.savefig(
    static_plot_path,
    dpi=150
)


print(
    f"График сохранен: {static_plot_path}"
)


plt.show()


# ----------------------------------------------------------------------
# Анимация
# ----------------------------------------------------------------------

fig, ax = plt.subplots(
    figsize=(12, 7)
)


first_time = times[0]

x_first = np.asarray(
    layers[first_time]["x"]
)

eta_first = smooth_eta(
    layers[first_time]["eta"]
)


line, = ax.plot(
    x_first,
    eta_first,
    linewidth=2
)


ax.set_xlim(
    min(x_first),
    max(x_first)
)


# ----------------------------------------------------------------------
# Определяем общий диапазон η для всей анимации
# уже после сглаживания.
#
# Благодаря этому ось Y не будет дергаться при каждом кадре.
# ----------------------------------------------------------------------

all_smoothed_eta = []

for time in times:

    eta_smooth = smooth_eta(
        layers[time]["eta"]
    )

    all_smoothed_eta.extend(
        eta_smooth
    )


eta_min = min(all_smoothed_eta)
eta_max = max(all_smoothed_eta)


# Небольшой запас сверху и снизу
eta_range = eta_max - eta_min

if eta_range < 1e-12:
    margin = 0.001
else:
    margin = 0.10 * eta_range


ax.set_ylim(
    eta_min - margin,
    eta_max + margin
)


ax.set_xlabel("x, м")
ax.set_ylabel("η, м")

ax.grid(True)


time_text = ax.text(
    0.02,
    0.95,
    "",
    transform=ax.transAxes,
    va="top",
    fontsize=11
)


# ----------------------------------------------------------------------
# Обновление одного кадра анимации
# ----------------------------------------------------------------------

def update(frame):

    current_time = animation_times[frame]

    x = np.asarray(
        layers[current_time]["x"]
    )

    eta_raw = np.asarray(
        layers[current_time]["eta"]
    )

    eta_smooth = smooth_eta(
        eta_raw
    )

    line.set_data(
        x,
        eta_smooth
    )

    time_text.set_text(
        f"t = {current_time:.2f} с"
    )

    ax.set_title(
        "Уравнение Кортевега — де Фриза: "
        "изменение решения во времени"
    )

    return line, time_text

animation_times = times[::2]


animation = FuncAnimation(
    fig,
    update,
    frames=len(times),
    interval=120,
    blit=False,
    repeat=True
)


plt.tight_layout()
plt.show()