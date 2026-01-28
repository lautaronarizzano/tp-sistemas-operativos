#ifndef MEMORIA_H
#define MEMORIA_H

#include <commons/config.h>
#include <commons/log.h>
#include <stdio.h>
#include <commons/bitarray.h>
#include <commons/collections/list.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <pthread.h>
#include "metricas.h"
#include "tablas.h"
#include "swap.h"
#include "../src/utils/protocolo.h"

typedef struct {
    int puerto;
    t_log* logger;
} data;

typedef struct{
  int socket_cliente;
  t_log* logger;
  op_code codigo_operacion;
} argumentos_servidor_memoria;

typedef struct{
  int pid;
  tabla_paginas* tabla_principal;
  metricas_proceso* metricas;
  char** instrucciones;
  int cantidad_instrucciones;
  int* marcos_asignados;
  int cantidad_paginas;
  pthread_mutex_t mutex_proc;
} proceso_mem;

extern int PUERTO_MEMORIA;
extern int TAM_MEMORIA;
extern int TAM_PAGINA;
extern int ENTRADAS_POR_TABLA;
extern int CANTIDAD_NIVELES;
extern int RETARDO_MEMORIA;
extern char* PATH_SWAPFILE;
extern int RETARDO_SWAP;
extern char* LOG_LEVEL;
extern char* DUMP_PATH;
extern char* PATH_INSTRUCCIONES;
extern int server_fd; //logica nueva

extern t_list* lista_procesos;
extern t_bitarray* bitmap_marcos;
extern char* bitmap_bits;
extern void* espacio_usuario;

t_config* inicializar_config(char* path);
t_log* inicializar_log(void);
argumentos_servidor_memoria* cargar_argumentos_m(t_log* logger, int puerto);

void inicializar_espacio_usuario(t_log* logger);
void destruir_espacio_usuario(void);
void inicializar_estructuras(t_log* logger);
void destruir_estructuras(void);

void cargar_datos(int puerto, t_log* logger, data* datos); //logica nueva
void* servidor_multihilo (data* datos); //logica nueva
void* hilo_cliente (void* arg);
int atender_peticion(int socket_cliente, t_log* logger);
char** cargar_instrucciones(char* nombreProc, int* cantidad, t_log* logger);

int reservar_marcos_para_proceso(int cantidad_paginas, int* marcos_asignados);
void liberar_marcos_de_proceso(int* marcos_asignados, int cantidad_paginas);
void* obtener_pagina_de_memoria(proceso_mem* proc, int pagina, t_log* logger);

void manejo_init_proc(int socket_cliente, t_log* logger, t_paquete* paquete);
void manejo_suspender_proc(int socket_cliente, t_log* logger, t_paquete* paquete);
void manejo_desuspender_proc(int socket_cliente, t_log* logger, t_paquete* paquete);
void manejo_pedir_instruccion(int socket_cliente, t_log* logger, t_paquete* paquete);
void manejo_finalizar_proc(int socket_cliente, t_log* logger, t_paquete* paquete);

void manejo_leer_memoria(int socket_cliente, t_log* logger, t_paquete* paquete);
void manejo_escribir_memoria(int socket_cliente, t_log* logger, t_paquete* paquete);
void manejo_memory_dump(int socket_cliente, t_log* logger, t_paquete* paquete);


/*
MUTEX
*/

extern pthread_mutex_t acc_lista_proc;
extern pthread_mutex_t mutex_bitmap_marcos;

#endif