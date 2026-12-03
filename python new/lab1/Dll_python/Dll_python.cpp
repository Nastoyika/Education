#include "pch.h"
#include "framework.h"
#include "Dll_python.h"
#include <vector>


// Слияние двух отсортированных частей массива
void merge(int* array, int* temp, int left, int middle, int right)
{
    int i = left;
    int j = middle;
    int k = left;

    // Сравниваем элементы левой и правой частей
    while (i < middle && j < right)
    {
        if (array[i] <= array[j])
        {
            temp[k] = array[i];
            i++;
        }
        else
        {
            temp[k] = array[j];
            j++;
        }

        k++;
    }

    // Копируем оставшиеся элементы левой части
    while (i < middle)
    {
        temp[k] = array[i];
        i++;
        k++;
    }

    // Копируем оставшиеся элементы правой части
    while (j < right)
    {
        temp[k] = array[j];
        j++;
        k++;
    }

    // Переносим отсортированные элементы в исходный массив
    for (int p = left; p < right; p++)
    {
        array[p] = temp[p];
    }
}


// Рекурсивное разделение массива
void merge_sort_recursive(int* array, int* temp, int left, int right)
{
    if (right - left <= 1)
    {
        return;
    }

    int middle = left + (right - left) / 2;

    merge_sort_recursive(array, temp, left, middle);
    merge_sort_recursive(array, temp, middle, right);

    merge(array, temp, left, middle, right);
}


// Экспортируемая функция для Python
extern "C" DLLPYTHON_API void merge_sort(int* array, int size)
{
    if (array == nullptr || size <= 1)
    {
        return;
    }

    std::vector<int> temp(size);

    merge_sort_recursive(array, temp.data(), 0, size);
}