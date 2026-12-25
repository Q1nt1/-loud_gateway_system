#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

#define MAX_NODE_LENGTH 32
#define MAX_LINE_LENGTH 256
#define BUFFER_CAPACITY 100
#define ARCHIVE_INTERVAL 60
#define ARCHIVE_RECORDS 50
#define ARCHIVE_FILL_PERCENT 80
#define REQUIRED_CONDITIONS 2
#define MINUTES_IN_DAY 1440
#define INITIAL_CAPACITY 16
#define ARCHIVE_FILE "archive.txt"
#define SORTED_FILE "archive_sorted.txt"
#define DEFAULT_INPUT_FILE "events.txt"

// Событие облачного шлюза
typedef struct {
    int h;
    int m;
    char node[MAX_NODE_LENGTH];
    int requests;
    int latency;
} Event;

// Динамический массив событий
typedef struct {
    Event* items;
    int count;
    int capacity;
} EventList;

// Счётчики работы программы
typedef struct {
    int received;
    int errors;
    int duplicates;
    int archived;
    int batches;
} Statistics;

// Объявления функций
int getTime(Event event);
int readInputLine(FILE* stream, char* input, int size);
int parseEvent(const char* input, Event* event);
int addEvent(EventList* list, Event event);
void freeList(EventList* list);
int isDuplicate(const EventList* history, Event event);
int getInterval(const Event* buffer, int count);
int countArchiveConditions(const Event* buffer, int count);
int writeEvents(const char* fileName, const char* mode, const Event* events, int count);
void flushBuffer(Event* buffer, int* bufferCount, Statistics* stats);
void processEvent(Event event, EventList* history, Event* buffer, int* bufferCount, Statistics* stats);
void inputEvents(FILE* stream, int interactive, EventList* history, Statistics* stats);
void inputFromKeyboard(EventList* history, Statistics* stats);
void inputFromFile(EventList* history, Statistics* stats);
int loadArchive(EventList* list);
void sortByTime(Event* events, int count);
int findClosest(const Event* events, int count, int value);
void printEvent(Event event);
void showArchive(void);
void sortArchive(void);
void searchArchive(void);
void clearArchive(EventList* history);
void printStatistics(const Statistics* stats);
int readMenuChoice(void);

// Главная функция программы
int main(void) {
#ifdef _WIN32
    // Консоль Windows переводится в UTF-8, в той же кодировке записаны строки программы
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    EventList history = { NULL, 0, 0 };
    Statistics stats = { 0, 0, 0, 0, 0 };

    int loaded = loadArchive(&history);
    if (loaded < 0) {
        printf("Ошибка выделения памяти!\n");
        return 1;
    }

    printf("Система облачных шлюзов. Архив событий.\n");
    printf("Из архива загружено записей для контроля дубликатов: %d\n", loaded);

    int choice = -1;
    while (choice != 0) {
        printf("\n========== МЕНЮ ==========\n");
        printf("1. Ввод событий с клавиатуры\n");
        printf("2. Загрузка событий из файла\n");
        printf("3. Просмотр архива\n");
        printf("4. Сортировка архива по времени\n");
        printf("5. Поиск записи по числу запросов\n");
        printf("6. Статистика\n");
        printf("7. Очистка архива\n");
        printf("0. Выход\n");
        printf("Ваш выбор: ");

        choice = readMenuChoice();
        printf("\n");

        switch (choice) {
        case 1: inputFromKeyboard(&history, &stats); break;
        case 2: inputFromFile(&history, &stats); break;
        case 3: showArchive(); break;
        case 4: sortArchive(); break;
        case 5: searchArchive(); break;
        case 6: printStatistics(&stats); break;
        case 7: clearArchive(&history); break;
        case 0: break;
        default: printf("Нет такого пункта меню.\n");
        }
    }

    printStatistics(&stats);
    freeList(&history);
    printf("\nПрограмма завершена.\n");
    return 0;
}

// Перевод времени в минуты от начала суток
int getTime(Event event) {
    return event.h * 60 + event.m;
}

// Чтение строки из потока
int readInputLine(FILE* stream, char* input, int size) {
    if (fgets(input, size, stream) == NULL) {
        return 0;
    }

    // Удаление символов конца строки
    input[strcspn(input, "\r\n")] = '\0';
    return 1;
}

// Разбор строки и проверка корректности полей
int parseEvent(const char* input, Event* event) {
    char extra;

    if (input == NULL || event == NULL) {
        return -1;
    }

    // Ровно пять полей, лишний текст после них недопустим
    if (sscanf(input, "%d:%d %31s %d %d %c",
        &event->h,
        &event->m,
        event->node,
        &event->requests,
        &event->latency,
        &extra) != 5) {
        return -1;
    }

    if (event->h < 0 || event->h > 23) {
        return -1;
    }

    if (event->m < 0 || event->m > 59) {
        return -1;
    }

    if (strlen(event->node) == 0) {
        return -1;
    }

    if (event->requests < 0 || event->latency < 0) {
        return -1;
    }

    return 1;
}

// Добавление события в динамический массив
int addEvent(EventList* list, Event event) {
    if (list->count == list->capacity) {
        int newCapacity = (list->capacity == 0) ? INITIAL_CAPACITY : list->capacity * 2;
        Event* items = (Event*)realloc(list->items, newCapacity * sizeof(Event));
        if (items == NULL) {
            return 0;
        }
        list->items = items;
        list->capacity = newCapacity;
    }

    list->items[list->count] = event;
    list->count++;
    return 1;
}

// Освобождение памяти динамического массива
void freeList(EventList* list) {
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

// Поиск дубликата: совпадают узел и оба показателя, время не учитывается
int isDuplicate(const EventList* history, Event event) {
    for (int i = 0; i < history->count; i++) {
        if (strcmp(history->items[i].node, event.node) == 0 &&
            history->items[i].requests == event.requests &&
            history->items[i].latency == event.latency) {
            return 1;
        }
    }
    return 0;
}

// Интервал между первой и последней записью буфера с учётом полуночи
int getInterval(const Event* buffer, int count) {
    if (count == 0) {
        return 0;
    }

    int interval = getTime(buffer[count - 1]) - getTime(buffer[0]);
    if (interval < 0) {
        interval += MINUTES_IN_DAY;
    }
    return interval;
}

// Подсчёт выполненных условий регламента архивации
int countArchiveConditions(const Event* buffer, int count) {
    int conditions = 0;

    // Условие 1: прошло не менее 60 минут
    if (getInterval(buffer, count) >= ARCHIVE_INTERVAL) {
        conditions++;
    }

    // Условие 2: накоплено не менее 50 записей
    if (count >= ARCHIVE_RECORDS) {
        conditions++;
    }

    // Условие 3: буфер заполнен не менее чем на 80%
    if (count * 100 >= BUFFER_CAPACITY * ARCHIVE_FILL_PERCENT) {
        conditions++;
    }

    return conditions;
}

// Запись массива событий в текстовый файл
int writeEvents(const char* fileName, const char* mode, const Event* events, int count) {
    FILE* file = fopen(fileName, mode);
    if (file == NULL) {
        printf("Ошибка открытия файла %s!\n", fileName);
        return 0;
    }

    for (int i = 0; i < count; i++) {
        fprintf(file, "%02d:%02d %s %d %d\n",
            events[i].h,
            events[i].m,
            events[i].node,
            events[i].requests,
            events[i].latency);
    }

    fclose(file);
    return 1;
}

// Сброс буфера в архив
void flushBuffer(Event* buffer, int* bufferCount, Statistics* stats) {
    if (*bufferCount == 0) {
        return;
    }

    if (writeEvents(ARCHIVE_FILE, "a", buffer, *bufferCount)) {
        printf(">>> В архив записано событий: %d\n", *bufferCount);
        stats->archived += *bufferCount;
        stats->batches++;
        *bufferCount = 0;
    }
}

// Обработка одного корректного события
void processEvent(Event event, EventList* history, Event* buffer, int* bufferCount, Statistics* stats) {
    stats->received++;

    if (isDuplicate(history, event)) {
        stats->duplicates++;
        printf("Дубликат: %02d:%02d %s %d %d отброшен.\n",
            event.h, event.m, event.node, event.requests, event.latency);
        return;
    }

    if (!addEvent(history, event)) {
        printf("Ошибка выделения памяти! Событие не сохранено.\n");
        return;
    }

    buffer[*bufferCount] = event;
    (*bufferCount)++;

    int conditions = countArchiveConditions(buffer, *bufferCount);
    if (conditions >= REQUIRED_CONDITIONS || *bufferCount == BUFFER_CAPACITY) {
        printf(">>> Регламент: %d мин, %d записей, заполнение %d%% (условий %d из 3).\n",
            getInterval(buffer, *bufferCount),
            *bufferCount,
            *bufferCount * 100 / BUFFER_CAPACITY,
            conditions);
        flushBuffer(buffer, bufferCount, stats);
    }
}

// Приём потока событий с клавиатуры или из файла
void inputEvents(FILE* stream, int interactive, EventList* history, Statistics* stats) {
    Event* buffer = (Event*)malloc(BUFFER_CAPACITY * sizeof(Event));
    if (buffer == NULL) {
        printf("Ошибка выделения памяти!\n");
        return;
    }

    int bufferCount = 0;
    int lineNumber = 0;
    int running = 1;
    char input[MAX_LINE_LENGTH];
    Event event;

    while (running && readInputLine(stream, input, sizeof(input))) {
        lineNumber++;

        if (input[0] == '\0') {
            // Пустая строка завершает ввод с клавиатуры, в файле пропускается
            if (interactive) {
                running = 0;
            }
        }
        else if (parseEvent(input, &event) == 1) {
            processEvent(event, history, buffer, &bufferCount, stats);
        }
        else {
            stats->errors++;
            if (interactive) {
                printf("Ошибка формата записи. Пропуск события.\n");
            }
            else {
                printf("Строка %d: ошибка формата, пропуск.\n", lineNumber);
            }
        }
    }

    // Остаток буфера сохраняется при завершении ввода
    flushBuffer(buffer, &bufferCount, stats);
    free(buffer);
}

// Ввод событий с клавиатуры
void inputFromKeyboard(EventList* history, Statistics* stats) {
    printf("Формат записи: час:минута узел запросы задержка\n");
    printf("Пример: 09:15 gw-eu1 1200 45\n");
    printf("Для завершения ввода оставьте строку пустой.\n\n");
    inputEvents(stdin, 1, history, stats);
}

// Загрузка событий из текстового файла
void inputFromFile(EventList* history, Statistics* stats) {
    char fileName[MAX_LINE_LENGTH];

    printf("Имя файла (Enter - %s): ", DEFAULT_INPUT_FILE);
    if (!readInputLine(stdin, fileName, sizeof(fileName))) {
        return;
    }
    if (fileName[0] == '\0') {
        strcpy(fileName, DEFAULT_INPUT_FILE);
    }

    FILE* file = fopen(fileName, "r");
    if (file == NULL) {
        printf("Не удалось открыть файл %s.\n", fileName);
        return;
    }

    int before = stats->received;
    inputEvents(file, 0, history, stats);
    fclose(file);
    printf("Из файла %s обработано событий: %d\n", fileName, stats->received - before);
}

// Чтение архивного файла в динамический массив
int loadArchive(EventList* list) {
    FILE* file = fopen(ARCHIVE_FILE, "r");
    if (file == NULL) {
        return 0;
    }

    char input[MAX_LINE_LENGTH];
    Event event;

    while (readInputLine(file, input, sizeof(input))) {
        if (parseEvent(input, &event) == 1) {
            if (!addEvent(list, event)) {
                fclose(file);
                return -1;
            }
        }
    }

    fclose(file);
    return list->count;
}

// Сортировка вставками по времени по возрастанию
void sortByTime(Event* events, int count) {
    for (int i = 1; i < count; i++) {
        Event key = events[i];
        int j = i - 1;

        while (j >= 0 && getTime(events[j]) > getTime(key)) {
            events[j + 1] = events[j];
            j--;
        }
        events[j + 1] = key;
    }
}

// Поиск записи, ближайшей к заданному числу запросов
int findClosest(const Event* events, int count, int value) {
    if (count == 0) {
        return -1;
    }

    int best = 0;
    int bestDifference = abs(events[0].requests - value);

    for (int i = 1; i < count; i++) {
        int difference = abs(events[i].requests - value);
        if (difference < bestDifference) {
            bestDifference = difference;
            best = i;
        }
    }

    return best;
}

// Вывод одного события
void printEvent(Event event) {
    printf("%02d:%02d %-12s %8d %8d\n",
        event.h, event.m, event.node, event.requests, event.latency);
}

// Просмотр содержимого архива
void showArchive(void) {
    EventList archive = { NULL, 0, 0 };

    if (loadArchive(&archive) <= 0) {
        printf("Архив пуст.\n");
        freeList(&archive);
        return;
    }

    printf("Время Узел          Запросы Задержка\n");
    for (int i = 0; i < archive.count; i++) {
        printEvent(archive.items[i]);
    }
    printf("Всего записей в архиве: %d\n", archive.count);

    freeList(&archive);
}

// Сортировка архива и сохранение результата в отдельный файл
void sortArchive(void) {
    EventList archive = { NULL, 0, 0 };

    if (loadArchive(&archive) <= 0) {
        printf("Архив пуст.\n");
        freeList(&archive);
        return;
    }

    sortByTime(archive.items, archive.count);

    printf("Архив, отсортированный по времени:\n");
    printf("Время Узел          Запросы Задержка\n");
    for (int i = 0; i < archive.count; i++) {
        printEvent(archive.items[i]);
    }

    if (writeEvents(SORTED_FILE, "w", archive.items, archive.count)) {
        printf("Результат сохранён в файл %s\n", SORTED_FILE);
    }

    freeList(&archive);
}

// Поиск записи архива по числу запросов
void searchArchive(void) {
    EventList archive = { NULL, 0, 0 };

    if (loadArchive(&archive) <= 0) {
        printf("Архив пуст.\n");
        freeList(&archive);
        return;
    }

    char input[MAX_LINE_LENGTH];
    int value;
    char extra;

    printf("Введите число запросов: ");
    if (!readInputLine(stdin, input, sizeof(input)) ||
        sscanf(input, "%d %c", &value, &extra) != 1 || value < 0) {
        printf("Ошибка: нужно неотрицательное целое число.\n");
        freeList(&archive);
        return;
    }

    int index = findClosest(archive.items, archive.count, value);
    printf("Ближайшая запись (отклонение %d):\n",
        abs(archive.items[index].requests - value));
    printEvent(archive.items[index]);

    freeList(&archive);
}

// Очистка архивного файла и истории дубликатов
void clearArchive(EventList* history) {
    if (!writeEvents(ARCHIVE_FILE, "w", NULL, 0)) {
        return;
    }

    history->count = 0;
    printf("Архив очищен.\n");
}

// Вывод итоговой статистики
void printStatistics(const Statistics* stats) {
    printf("Статистика сеанса:\n");
    printf("Получено событий: %d\n", stats->received);
    printf("Ошибочных строк: %d\n", stats->errors);
    printf("Отброшено дубликатов: %d\n", stats->duplicates);
    printf("Записано в архив: %d\n", stats->archived);
    printf("Сбросов буфера в архив: %d\n", stats->batches);
}

// Чтение номера пункта меню
int readMenuChoice(void) {
    char input[MAX_LINE_LENGTH];
    int choice;
    char extra;

    if (!readInputLine(stdin, input, sizeof(input))) {
        return 0;
    }

    if (sscanf(input, "%d %c", &choice, &extra) != 1) {
        return -1;
    }

    return choice;
}