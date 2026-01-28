#include "metricas.h"
#include "memoria.h"
#include <stdlib.h>
#include <stdlib.h>

pthread_mutex_t mutex_metricas = PTHREAD_MUTEX_INITIALIZER;

//Crea una estructura de metricas para un proceso asociado a su PID
metricas_proceso* crear_metricas(int pid){
    metricas_proceso* m = malloc(sizeof(metricas_proceso));
    m->pid = pid;
    m->accesos_tablas_paginas = 0;
    m->instrucciones_solicitadas = 0;
    m->bajadas_swap = 0;
    m->subidas_memoria = 0;
    m->lecturas_memoria = 0;
    m->escrituras_memoria = 0;
    return m;
}

//Libera la estructura de metricas de un proceso
void destruir_metricas(metricas_proceso* m){
    free(m);
}

//Loguea las metricas de un proceso
void mostrar_metricas_log(metricas_proceso* m, t_log* logger){
    pthread_mutex_lock(&mutex_metricas);
    log_info(logger, "## PID: %d - Proceso Destruido - Métricas - Acc.T.Pag: %d; Inst.Sol.: %d; SWAP: %d; Mem.Prin.: %d; Lec.Mem.: %d; Esc.Mem.: %d",
    m->pid, m->accesos_tablas_paginas, m->instrucciones_solicitadas, m->bajadas_swap, 
    m->subidas_memoria, m->lecturas_memoria, m->escrituras_memoria);               
    pthread_mutex_unlock(&mutex_metricas);
}

void inc_accesos_tablas(metricas_proceso* m) { 
    pthread_mutex_lock(&mutex_metricas);
    m->accesos_tablas_paginas++; 
    pthread_mutex_unlock(&mutex_metricas);
} //Contador de accesos a tablas
void inc_instrucciones(metricas_proceso* m) { 
    pthread_mutex_lock(&mutex_metricas);
    m->instrucciones_solicitadas++; 
    pthread_mutex_unlock(&mutex_metricas);
} //Contador de instr. solicitadas
void inc_bajadas_swap(metricas_proceso* m) {
    pthread_mutex_lock(&mutex_metricas);
    m->bajadas_swap++; 
    pthread_mutex_unlock(&mutex_metricas);
} //Contador de bajadas a swap
void inc_subidas_memoria(metricas_proceso* m) { 
    pthread_mutex_lock(&mutex_metricas);
    m->subidas_memoria++; 
    pthread_mutex_unlock(&mutex_metricas);
} //Contador de subidas a MP
void inc_lecturas_memoria(metricas_proceso* m) { 
    pthread_mutex_lock(&mutex_metricas);
    m->lecturas_memoria++; 
    pthread_mutex_unlock(&mutex_metricas);
} //Contador de lecturas de memoria
void inc_escrituras_memoria(metricas_proceso* m) { 
    pthread_mutex_lock(&mutex_metricas);
    m->escrituras_memoria++; 
    pthread_mutex_unlock(&mutex_metricas);
} //Contador de escrituras de memoria

