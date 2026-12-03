import random
import time
import ctypes
from pathlib import Path


# Путь к папке с Python-файлом
BASE_DIR = Path(__file__).resolve().parent

# Путь к DLL
DLL_PATH = BASE_DIR / "Dll_python" / "x64" / "Release" / "DLLpython.dll"


# --------------------------------------------------
# 1. Сортировка слиянием (Python)
# --------------------------------------------------
def merge_sort(array):
    if len(array) <= 1:
        return array.copy()

    middle = len(array) // 2

    left = merge_sort(array[:middle])
    right = merge_sort(array[middle:])

    return merge(left, right)


def merge(left, right):
    result = []

    i = 0
    j = 0

    while i < len(left) and j < len(right):
        if left[i] <= right[j]:
            result.append(left[i])
            i += 1
        else:
            result.append(right[j])
            j += 1

    result.extend(left[i:])
    result.extend(right[j:])

    return result


# --------------------------------------------------
# 2. Генерация массива
# --------------------------------------------------
def generate_array(size):
    return [random.randint(-50000, 50000) for _ in range(size)]


# --------------------------------------------------
# 3. Запись массива в файл
# --------------------------------------------------
def write_array(file, array):
    for i in range(0, len(array), 20):
        file.write(" ".join(str(x) for x in array[i:i + 20]))
        file.write("\n")


# --------------------------------------------------
# 4. Основная программа
# --------------------------------------------------
def main():

    # Генерация исходного массива
    array = generate_array(10000)

    # Запись исходного массива в файл
    with open(BASE_DIR / "array.txt", "w", encoding="utf-8") as file:
        write_array(file, array)

    print("Создан массив из 10000 чисел.")
    print("Исходный массив записан в array.txt.\n")

    # Подключение DLL
    dll = ctypes.CDLL(str(DLL_PATH))

    dll.merge_sort.argtypes = [
        ctypes.POINTER(ctypes.c_int),
        ctypes.c_int
    ]

    dll.merge_sort.restype = None

    # Файл с результатами сортировок
    with open(BASE_DIR / "sorted.txt", "w", encoding="utf-8") as file:

        # ------------------------------------------
        # Сортировка слиянием на Python
        # ------------------------------------------
        start_time = time.perf_counter()

        sorted_python = merge_sort(array)

        end_time = time.perf_counter()
        python_time = end_time - start_time

        print("Сортировка слиянием (Python)")
        print(f"Время: {python_time:.6f} секунд\n")

        file.write("=== Сортировка слиянием (Python) ===\n")
        write_array(file, sorted_python)
        file.write("\n")

        # ------------------------------------------
        # Сортировка слиянием на C++
        # ------------------------------------------
        start_time = time.perf_counter()

        cpp_array = (ctypes.c_int * len(array))(*array)

        dll.merge_sort(cpp_array, len(array))

        sorted_cpp = list(cpp_array)

        end_time = time.perf_counter()
        cpp_time = end_time - start_time

        print("Сортировка слиянием (C++)")
        print(f"Время: {cpp_time:.6f} секунд\n")

        file.write("=== Сортировка слиянием (C++) ===\n")
        write_array(file, sorted_cpp)
        file.write("\n")

        # ------------------------------------------
        # Встроенная сортировка Python
        # ------------------------------------------
        start_time = time.perf_counter()

        sorted_builtin = array.copy()
        sorted_builtin.sort()

        end_time = time.perf_counter()
        builtin_time = end_time - start_time

        print("Встроенная сортировка Python (sort)")
        print(f"Время: {builtin_time:.6f} секунд\n")

        file.write("=== Встроенная сортировка Python (sort) ===\n")
        write_array(file, sorted_builtin)

    # ----------------------------------------------
    # Проверка результатов
    # ----------------------------------------------
    if sorted_python == sorted_cpp == sorted_builtin:
        print("Проверка успешна: все три массива совпадают.")
    else:
        print("Ошибка: результаты сортировок отличаются!")

    print("Результаты записаны в sorted.txt.")

# Запуск программы
if __name__ == "__main__":
    main()