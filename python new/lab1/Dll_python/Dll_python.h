// Приведенный ниже блок ifdef — это стандартный метод создания макросов, упрощающий процедуру
// экспорта из библиотек DLL. Все файлы данной DLL скомпилированы с использованием символа DLLPYTHON_EXPORTS
// Символ, определенный в командной строке. Этот символ не должен быть определен в каком-либо проекте,
// использующем данную DLL. Благодаря этому любой другой проект, исходные файлы которого включают данный файл, видит
// функции DLLPYTHON_API как импортированные из DLL, тогда как данная DLL видит символы,
// определяемые данным макросом, как экспортированные.
#pragma once

#ifdef DLLPYTHON_EXPORTS
#define DLLPYTHON_API __declspec(dllexport)
#else
#define DLLPYTHON_API __declspec(dllimport)
#endif

extern "C" DLLPYTHON_API void merge_sort(int* array, int size);