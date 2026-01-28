#ifndef MEMORIA_USUARIO_H
#define MEMORIA_USUARIO_H

#include <stdint.h>
#include <string.h>
#include <pthread.h>
#include "memoria.h"

typedef struct{
  int pid;
  int pagina_nivel_1; //raiz
  int pagina_nivel_2; //pagina
  int pagina_nivel_3; //data
} solicitud_marco_memoria_t;

proceso_mem* buscar_proceso_por_pid(int pid);
void manejo_leer_memoria(int socket_cliente, t_log* logger, t_paquete* paquete);
void manejo_escribir_memoria(int socket_cliente, t_log* logger, t_paquete* paquete);
void manejo_memory_dump(int socket_cliente, t_log* logger, t_paquete* paquete);
void manejo_solicitud_marco(int socket_cliente, t_log* logger, t_paquete* paquete);

/*
MUTEX
*/
extern pthread_mutex_t mutex_espacio_usuario;
extern pthread_mutex_t mutex_archivo_dump;

#endif