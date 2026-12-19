#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <locale.h>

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
void sortByTime(Event* events, int count);
int findClosest(const Event* events, int count, int value);

// Главная функция программы
int main(void) {
    setlocale(LC_ALL, "Russian");

    EventList history = { NULL, 0, 0 };
    Statistics stats = { 0, 0, 0, 0, 0 };

    printf("Система облачных шлюзов. Архив событий.\n");
    printf("1 - ввод с клавиатуры, 2 - загрузка из файла: ");

    char input[MAX_LINE_LENGTH];
    if (readInputLine(stdin, input, sizeof(input)) && strcmp(input, "2") == 0) {
        inputFromFile(&history, &stats);
    }
    else {
        inputFromKeyboard(&history, &stats);
    }

    printf("\nПолучено событий: %d\n", stats.received);
    printf("Ошибочных строк: %d\n", stats.errors);
    printf("Отброшено дубликатов: %d\n", stats.duplicates);
    printf("Записано в архив: %d\n", stats.archived);

    freeList(&history);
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
