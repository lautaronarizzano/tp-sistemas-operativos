#include "swap.h"
#include "memoria_usuario.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

t_list* tabla_swap = NULL;
static char* swap_path = NULL;
static size_t swap_size = 0;

pthread_mutex_t mutex_tabla_swap = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_archivo_swap = PTHREAD_MUTEX_INITIALIZER;
extern pthread_mutex_t mutex_espacio_usuario;

//Inicializa el archivo de swap y la tabla de swap
bool inicializar_swap (const char* path, int tamanio){
    FILE* swapfile = fopen(path, "wb+");
    if (!swapfile) return false;     //tear down
    ftruncate(fileno(swapfile), tamanio); // Ajusta el tamaño del archivo
    fclose(swapfile);
    swap_path = strdup(path);
    swap_size = tamanio;
    tabla_swap = list_create(); // Crea la tabla de swap
    return true;
}

//Libera recursos asociados al swap (tabla y path)
void finalizar_swap(void) {
    if (swap_path) free(swap_path);
    if (tabla_swap) {
        pthread_mutex_lock(&mutex_tabla_swap);
        list_destroy_and_destroy_elements(tabla_swap, free);
        tabla_swap = NULL;
        pthread_mutex_unlock(&mutex_tabla_swap);
    }
}

//Busca el primer offset libre en el archivo de swap
uint32_t buscar_offset_libre (size_t tamanio_pagina){
    pthread_mutex_lock(&mutex_tabla_swap);
    uint32_t offset = 0;
    while (offset + tamanio_pagina <= swap_size) {
        bool ocupado = false;
        for (int i = 0; i < list_size(tabla_swap); i++) {
            entrada_swap_t* entrada = list_get(tabla_swap, i);
            if (entrada->offset == offset) {
                ocupado = true;
                break;
            }
        }
        if (!ocupado){
            pthread_mutex_unlock(&mutex_tabla_swap);
            return offset; // Retorna el primer offset libre
        }
        offset += tamanio_pagina; // Incrementa el offset por el tamaño de la página
    }
    pthread_mutex_unlock(&mutex_tabla_swap);
    return (uint32_t)-1; // No hay espacio libre
}

//Busca el offset de una pagina especifica de un proceso en swap
uint32_t buscar_offset_de_pagina(uint32_t pid, uint32_t pagina){
    pthread_mutex_lock(&mutex_tabla_swap);
    for (int i = 0; i < list_size(tabla_swap); i++){
        entrada_swap_t* entrada = list_get(tabla_swap, i);//AVERIGUAR SEMAFORO
        if (entrada->pid == pid && entrada->pagina == pagina) {
            pthread_mutex_unlock(&mutex_tabla_swap);
            return entrada->offset; // Retorna el offset de la página
        }
    }
    pthread_mutex_unlock(&mutex_tabla_swap);
    return (uint32_t) -1;
}

//Escribe una pagina en el archivo swap y actualiza la tabla de swap
bool escribir_pagina_en_swap (uint32_t pid, uint32_t pagina, void* buffer, size_t tamanio_pagina) {
    uint32_t offset = buscar_offset_libre(tamanio_pagina);
    if (offset == (uint32_t)-1) return false;     //tear down

    
    pthread_mutex_lock(&mutex_archivo_swap);
    FILE* swapfile = fopen(swap_path, "rb+"); 
    if (!swapfile){ //tear down
        pthread_mutex_unlock(&mutex_archivo_swap);
        return false;
    }

    //escribe pagina de espacio usuario en swap
    pthread_mutex_lock(&mutex_espacio_usuario);
    fseek(swapfile, offset, SEEK_SET);
    fwrite(buffer, tamanio_pagina, 1, swapfile);
    fclose(swapfile);
    pthread_mutex_unlock(&mutex_espacio_usuario);
    pthread_mutex_unlock(&mutex_archivo_swap);
    

    pthread_mutex_lock(&mutex_tabla_swap);
    for (int i = list_size(tabla_swap) - 1; i >= 0; i--) {
        entrada_swap_t* entrada = list_get(tabla_swap, i);
        if (entrada->pid == pid && entrada->pagina == pagina) {
            list_remove(tabla_swap, i);
            free(entrada);
        }
    }

    entrada_swap_t* entrada = malloc(sizeof(entrada_swap_t)); 
    entrada->pid = pid;
    entrada->pagina = pagina;
    entrada->offset = offset;

    list_add(tabla_swap, entrada);

    pthread_mutex_unlock(&mutex_tabla_swap);

    return true;
}

//Lee una pagina del archivo swap al buffer
bool leer_pagina_de_swap (uint32_t pid, uint32_t pagina, void* buffer, size_t tamanio_pagina) {
    uint32_t offset = buscar_offset_de_pagina(pid, pagina);
    if (offset == (uint32_t)-1) return false;     //tear down
    pthread_mutex_lock(&mutex_archivo_swap);
    FILE* swapfile = fopen(swap_path, "rb+");
    if (!swapfile) {
        pthread_mutex_unlock(&mutex_archivo_swap);
        return false;     //tear down
    }
    fseek(swapfile, offset, SEEK_SET);
    pthread_mutex_lock(&mutex_espacio_usuario);
    fread(buffer, tamanio_pagina, 1, swapfile);
    pthread_mutex_unlock(&mutex_espacio_usuario);
    fclose(swapfile);
    pthread_mutex_unlock(&mutex_archivo_swap);

    return true;
}

//Elimina las paginas de un proceso en swap
void eliminar_paginas_de_proceso_en_swap (uint32_t pid){
    if(tabla_swap!=NULL){ 
        pthread_mutex_lock(&mutex_tabla_swap);
        for (int i = list_size(tabla_swap) - 1;  0 <= i ; i--) {
            entrada_swap_t* entrada = list_get(tabla_swap, i);
            if (entrada->pid == pid) {
                // Limpiar contenido en swap
                pthread_mutex_lock(&mutex_archivo_swap);
                FILE* swapfile = fopen(swap_path, "rb+");
                if (swapfile) {
                    fseek(swapfile, entrada->offset, SEEK_SET);
                    char* vacio = calloc(1, TAM_PAGINA);
                    fwrite(vacio, TAM_PAGINA, 1, swapfile);
                    fclose(swapfile);
                    free(vacio);
                }
                pthread_mutex_unlock(&mutex_archivo_swap);
                list_remove(tabla_swap, i);
                free (entrada);
            }
        }
        pthread_mutex_unlock(&mutex_tabla_swap);
    }
}
