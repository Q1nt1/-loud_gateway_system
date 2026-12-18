#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <locale.h>

#define MAX_NODE_LENGTH 32
#define MAX_LINE_LENGTH 256
#define MINUTES_IN_DAY 1440

// Событие облачного шлюза
typedef struct {
    int h;
    int m;
    char node[MAX_NODE_LENGTH];
    int requests;
    int latency;
} Event;

// Объявления функций
int getTime(Event event);
int readInputLine(FILE* stream, char* input, int size);
int parseEvent(const char* input, Event* event);

// Главная функция программы
int main(void) {
    setlocale(LC_ALL, "Russian");

    char input[MAX_LINE_LENGTH];
    Event event;
    int received = 0;
    int errors = 0;

    printf("Система облачных шлюзов. Архив событий.\n");
    printf("Формат записи: час:минута узел запросы задержка\n");
    printf("Для завершения ввода оставьте строку пустой.\n\n");

    while (readInputLine(stdin, input, sizeof(input)) && input[0] != '\0') {
        if (parseEvent(input, &event) == 1) {
            received++;
            printf("Принято: %02d:%02d %s %d %d (%d мин от начала суток)\n",
                event.h, event.m, event.node, event.requests, event.latency, getTime(event));
        }
        else {
            errors++;
            printf("Ошибка формата записи. Пропуск события.\n");
        }
    }

    printf("\nПолучено событий: %d\n", received);
    printf("Ошибочных строк: %d\n", errors);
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
