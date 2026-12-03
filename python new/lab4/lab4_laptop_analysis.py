# Лабораторная работа № 4. Вариант 1.
# Анализ набора данных о стоимости ноутбуков.

from pathlib import Path
import tkinter as tk
from tkinter import ttk, messagebox

import pandas as pd
from matplotlib.figure import Figure
from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg


DATA_FILE = Path(__file__).resolve().parent / "laptop_price - dataset.csv"
CLEAN_FILE = Path(__file__).resolve().parent / "laptop_price_cleaned.csv"

NUMERIC_COLUMNS = [
    "Inches", "CPU_Frequency (GHz)", "RAM (GB)",
    "Weight (kg)", "Price (Euro)"
]

REQUIRED_COLUMNS = ["Company", "Product", "TypeName", "CPU_Type", "Price (Euro)"]


def load_and_clean(path):
    # Чтение данных и проверка обязательных столбцов
    data = pd.read_csv(path, encoding="utf-8-sig")
    missing_columns = [name for name in REQUIRED_COLUMNS if name not in data.columns]
    if missing_columns:
        raise ValueError("Отсутствуют столбцы: " + ", ".join(missing_columns))

    initial_count = len(data)

    # Удаление лишних пробелов и обозначений пустых значений
    for column in data.select_dtypes(include=["object", "string"]).columns:
        values = data[column].astype("string").str.strip()
        empty_values = values.str.lower().isin(["", "-", "?", "n/a", "na", "null", "none", "nan"])
        data[column] = values.mask(empty_values)

    # Преобразование числовых столбцов
    for column in NUMERIC_COLUMNS:
        if column in data.columns:
            data[column] = pd.to_numeric(data[column], errors="coerce")

    # Удаление записей с неполными данными и точных дубликатов
    complete_data = data.dropna().copy()
    incomplete_count = initial_count - len(complete_data)
    duplicate_count = int(complete_data.duplicated().sum())
    clean_data = complete_data.drop_duplicates().reset_index(drop=True)

    if clean_data.empty:
        raise ValueError("После очистки не осталось записей для анализа.")

    report = {
        "initial": initial_count,
        "incomplete": incomplete_count,
        "duplicates": duplicate_count,
        "final": len(clean_data),
    }
    return clean_data, report


def add_heading(parent, title, subtitle=""):
    # Заголовок раздела
    ttk.Label(parent, text=title, style="Title.TLabel").pack(anchor="w", padx=18, pady=(18, 5))
    if subtitle:
        ttk.Label(parent, text=subtitle, style="Info.TLabel", wraplength=1000).pack(
            anchor="w", padx=18, pady=(0, 12)
        )


def add_table(parent, columns, rows, widths=None):
    # Таблица с вертикальной прокруткой
    holder = ttk.Frame(parent)
    holder.pack(fill="both", expand=True, padx=18, pady=(5, 15))
    table = ttk.Treeview(holder, columns=columns, show="headings")
    for i, name in enumerate(columns):
        width = widths[i] if widths else 190
        table.heading(name, text=name)
        table.column(name, width=width, minwidth=70, anchor="w", stretch=True)
    for row in rows:
        table.insert("", "end", values=row)
    scrollbar = ttk.Scrollbar(holder, orient="vertical", command=table.yview)
    table.configure(yscrollcommand=scrollbar.set)
    scrollbar.pack(side="right", fill="y")
    table.pack(side="left", fill="both", expand=True)
    return table


def add_chart(parent, labels, values, title, x_label, unit, left_margin):
    # Горизонтальная столбчатая диаграмма
    figure = Figure(figsize=(10, 5), dpi=100)
    axis = figure.add_subplot(111)
    bars = axis.barh(labels, values, color="#3567A6")
    max_value = max(values) if values else 1
    axis.set_xlim(0, max_value * 1.21)
    axis.set_xlabel(x_label)
    axis.set_title(title, fontsize=12, pad=12)
    axis.grid(axis="x", alpha=0.25)
    axis.set_axisbelow(True)
    for bar, value in zip(bars, values):
        axis.text(
            bar.get_width() + max_value * 0.015,
            bar.get_y() + bar.get_height() / 2,
            f"{value:,.2f}{unit}".replace(",", " "),
            va="center", fontsize=9
        )
    figure.subplots_adjust(left=left_margin, right=0.95, top=0.88, bottom=0.12)
    canvas = FigureCanvasTkAgg(figure, master=parent)
    canvas.draw()
    canvas.get_tk_widget().pack(fill="both", expand=True, padx=10, pady=8)


def build_app(data, report):
    # Создание главного окна и вкладок
    root = tk.Tk()
    root.title("Лабораторная № 4 — Анализ цен ноутбуков")
    root.geometry("1120x760")
    root.minsize(850, 620)

    style = ttk.Style(root)
    style.configure("Title.TLabel", font=("Segoe UI", 16, "bold"))
    style.configure("Info.TLabel", font=("Segoe UI", 10))
    style.configure("Value.TLabel", font=("Segoe UI", 12, "bold"))

    tabs = ttk.Notebook(root)
    tabs.pack(fill="both", expand=True, padx=10, pady=10)

    overview_tab = ttk.Frame(tabs)
    companies_tab = ttk.Frame(tabs)
    prices_tab = ttk.Frame(tabs)
    extremes_tab = ttk.Frame(tabs)
    cpu_tab = ttk.Frame(tabs)

    tabs.add(overview_tab, text="Обзор и очистка")
    tabs.add(companies_tab, text="Производители")
    tabs.add(prices_tab, text="Средняя цена")
    tabs.add(extremes_tab, text="Мин. и макс. цена")
    tabs.add(cpu_tab, text="Процессоры")

    # Отчёт об очистке данных
    add_heading(overview_tab, "Проверка и очистка набора данных", "Очистка выполняется до всех расчётов.")
    summary = [
        ("Записей в исходном файле", report["initial"]),
        ("Удалено записей с пропусками", report["incomplete"]),
        ("Удалено полных дубликатов", report["duplicates"]),
        ("Записей после очистки", report["final"]),
        ("Количество производителей", data["Company"].nunique()),
        ("Количество типов ноутбуков", data["TypeName"].nunique()),
        ("Количество типов процессоров", data["CPU_Type"].nunique()),
    ]
    add_table(overview_tab, ["Показатель", "Значение"], summary, [440, 150])

    # Алфавитный список производителей
    add_heading(companies_tab, "Производители ноутбуков", "Компании расположены в алфавитном порядке.")
    company_counts = data["Company"].value_counts()
    company_names = sorted(company_counts.index, key=str.casefold)
    company_rows = [(i, name, int(company_counts[name])) for i, name in enumerate(company_names, 1)]
    add_table(companies_tab, ["№", "Компания", "Количество устройств"], company_rows, [65, 360, 200])

    # Средняя стоимость устройств по типам
    add_heading(prices_tab, "Средняя цена ноутбуков по типам", "Средняя арифметическая цена в евро.")
    type_prices = data.groupby("TypeName")["Price (Euro)"].mean().sort_values()
    add_chart(
        prices_tab,
        type_prices.index.tolist(), type_prices.tolist(),
        "Средняя стоимость ноутбуков", "Евро", " €", 0.22
    )

    # Самое дорогое и самое дешёвое устройства
    add_heading(extremes_tab, "Самое дорогое и самое дешёвое устройство")
    expensive = data.loc[data["Price (Euro)"].idxmax()]
    cheap = data.loc[data["Price (Euro)"].idxmin()]
    for title, item in (("Самое дорогое устройство", expensive), ("Самое дешёвое устройство", cheap)):
        block = ttk.LabelFrame(extremes_tab, text=title, padding=18)
        block.pack(fill="x", padx=18, pady=12)
        info = [
            ("Производитель", item["Company"]),
            ("Модель", item["Product"]),
            ("Тип ноутбука", item["TypeName"]),
            ("Цена", f'{item["Price (Euro)"]:,.2f} €'.replace(",", " ")),
        ]
        for row_number, (name, value) in enumerate(info):
            ttk.Label(block, text=name + ":", width=19).grid(row=row_number, column=0, sticky="w", pady=3)
            ttk.Label(block, text=str(value), style="Value.TLabel", wraplength=760).grid(
                row=row_number, column=1, sticky="w", pady=3
            )

    # Процентное распределение типов процессоров
    add_heading(cpu_tab, "Популярность типов процессоров", "На диаграмме — 15 наиболее распространённых типов и общая группа остальных. В таблице — все типы.")
    counts = data["CPU_Type"].value_counts()
    top = counts.head(15)
    other_count = int(counts.iloc[15:].sum())
    chart_labels = top.index.tolist()[::-1]
    chart_values = (top / len(data) * 100).tolist()[::-1]
    if other_count:
        chart_labels.insert(0, f"Остальные ({len(counts) - len(top)} типов)")
        chart_values.insert(0, other_count / len(data) * 100)

    splitter = ttk.Panedwindow(cpu_tab, orient="vertical")
    splitter.pack(fill="both", expand=True)
    chart_frame = ttk.Frame(splitter)
    table_frame = ttk.Frame(splitter)
    splitter.add(chart_frame, weight=3)
    splitter.add(table_frame, weight=2)
    add_chart(chart_frame, chart_labels, chart_values, "Доля типов процессоров", "Доля от всех ноутбуков, %", " %", 0.33)
    cpu_rows = [
        (i, name, int(count), f"{count / len(data) * 100:.2f} %")
        for i, (name, count) in enumerate(counts.items(), 1)
    ]
    add_table(table_frame, ["№", "Тип процессора", "Количество", "Доля"], cpu_rows, [50, 330, 110, 95])

    root.mainloop()


def main():
    # Загрузка, очистка и открытие приложения
    try:
        data, report = load_and_clean(DATA_FILE)
        data.to_csv(CLEAN_FILE, index=False, encoding="utf-8-sig")
    except (OSError, ValueError, pd.errors.ParserError) as error:
        app = tk.Tk()
        app.withdraw()
        messagebox.showerror("Ошибка загрузки данных", str(error))
        app.destroy()
        return

    build_app(data, report)


if __name__ == "__main__":
    main()