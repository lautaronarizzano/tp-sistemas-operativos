#ifndef SWAP_H
#define SWAP_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <pthread.h>
#include <commons/collections/list.h>

typedef struct {
    uint32_t pid;
    uint32_t pagina;
    uint32_t offset;
} entrada_swap_t;

extern t_list* tabla_swap;
extern int TAM_PAGINA;

//Inicializacion
bool inicializar_swap(const char* path, int tamanio);
void finalizar_swap(void);

//Operaciones
bool escribir_pagina_en_swap (uint32_t pid, uint32_t pagina, void* buffer, size_t tamanio_pagina);
bool leer_pagina_de_swap (uint32_t pid, uint32_t pagina, void* buffer, size_t tamanio_pagina);
void eliminar_paginas_de_proceso_en_swap(uint32_t pid);

//Utils
uint32_t buscar_offset_libre (size_t tamanio_pagina);
uint32_t buscar_offset_de_pagina(uint32_t pid, uint32_t pagina);

/*
MUTEX
*/

extern pthread_mutex_t mutex_tabla_swap;
extern pthread_mutex_t mutex_archivo_swap;

#endif