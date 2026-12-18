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
#define MINUTES_IN_DAY 1440
#define INITIAL_CAPACITY 16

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

// Главная функция программы
int main(void) {
    setlocale(LC_ALL, "Russian");

    EventList history = { NULL, 0, 0 };
    Statistics stats = { 0, 0, 0, 0, 0 };
    char input[MAX_LINE_LENGTH];
    Event event;

    printf("Система облачных шлюзов. Архив событий.\n");
    printf("Формат записи: час:минута узел запросы задержка\n");
    printf("Для завершения ввода оставьте строку пустой.\n\n");

    while (readInputLine(stdin, input, sizeof(input)) && input[0] != '\0') {
        if (parseEvent(input, &event) != 1) {
            stats.errors++;
            printf("Ошибка формата записи. Пропуск события.\n");
            continue;
        }

        stats.received++;
        if (isDuplicate(&history, event)) {
            stats.duplicates++;
            printf("Дубликат отброшен.\n");
        }
        else if (!addEvent(&history, event)) {
            printf("Ошибка выделения памяти!\n");
            break;
        }
    }

    printf("\nПолучено событий: %d\n", stats.received);
    printf("Ошибочных строк: %d\n", stats.errors);
    printf("Отброшено дубликатов: %d\n", stats.duplicates);
    printf("Уникальных событий: %d\n", history.count);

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
