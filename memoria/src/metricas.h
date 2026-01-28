#ifndef METRICAS_H
#define METRICAS_H

#include <commons/log.h>
#include <pthread.h>

typedef struct {
    int pid;
    int accesos_tablas_paginas;
    int instrucciones_solicitadas;
    int bajadas_swap;
    int subidas_memoria;
    int lecturas_memoria;
    int escrituras_memoria;
} metricas_proceso;

metricas_proceso* crear_metricas (int pid);
void mostrar_metricas_log(metricas_proceso* m, t_log* logger);
void destruir_metricas(metricas_proceso* m);

void inc_accesos_tablas(metricas_proceso* m);
void inc_instrucciones(metricas_proceso* m);
void inc_bajadas_swap(metricas_proceso* m);
void inc_subidas_memoria(metricas_proceso* m);
void inc_lecturas_memoria(metricas_proceso* m);
void inc_escrituras_memoria(metricas_proceso* m);

extern pthread_mutex_t mutex_metricas;

#endif