#include <pthread.h>
#include <stdio.h>
#include "utils/hello.h"
//#include "utils/protocolo.h"
#include "cpu.h"

extern t_list* CACHE;
extern t_list* TLB;

int main(int argc, char* argv[]){
    if (argc != 4) {
        printf("Uso: %s [identificador_cpu]\n", argv[0]);
        return EXIT_FAILURE;
    }
    char* identificador_cpu = argv[1];
    char* path_config = argv[2];
    char* path_config_memoria = argv[3];
    t_log* cpu_log = inicializar_cpu_log(identificador_cpu);
    cpu_config_t* cpu_config = inicializar_cpu_config(path_config,path_config_memoria);
    inicializar_tlb(cpu_config->entradas_tlb);
    inicializar_cache(cpu_config->entradas_cache, cpu_config->tam_pagina);

    pthread_t hilo_dispatch, hilo_interrupt;
    argumentos_conexion_cpu* argumentos_dispatch = cargar_argumentos_cpu(cpu_config, cpu_log, identificador_cpu, "DISPATCH");
    // argumentos_conexion* argumentos_dispatch = cargar_argumentos(IP_KERNEL, cpu_log, PUERTO_KERNEL_DISPATCH, identificador_cpu, "DISPATCH");
    //pthread_mutex_lock(&mutex_creacion_hilo);
    pthread_create(&hilo_dispatch, NULL, conectar_kernel_dispatch, argumentos_dispatch);
    //pthread_mutex_unlock(&mutex_creacion_hilo);

    argumentos_conexion_cpu* interrupt = cargar_argumentos_cpu(cpu_config, cpu_log, identificador_cpu, "INTERRUPT");
    // argumentos_conexion* interrupt = cargar_argumentos(IP_KERNEL, cpu_log, PUERTO_KERNEL_INTERRUPT, identificador_cpu, "INTERRUPT");
    //pthread_mutex_lock(&mutex_creacion_hilo);
    pthread_create(&hilo_interrupt, NULL, conectar_kernel_interrupt, interrupt);
    //pthread_mutex_unlock(&mutex_creacion_hilo);

    pthread_join(hilo_dispatch, NULL);
    pthread_join(hilo_interrupt, NULL);

    liberar_recursos_cpu(cpu_config->entradas_cache);
    config_destroy(cpu_config->config_mem);
    config_destroy(cpu_config->configuracion);
    //if(cpu_config->reemplazo_cache) free(cpu_config->reemplazo_cache);
    //if(cpu_config->log_level) free(cpu_config->log_level);
    if(cpu_config) free(cpu_config);
    log_destroy(cpu_log);

    return 0;
}
