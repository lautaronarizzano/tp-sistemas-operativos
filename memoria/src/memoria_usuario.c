#include "memoria_usuario.h"
#include "memoria.h"
#include "swap.h"
#include "metricas.h"
#include "tablas.h"
#include <time.h>
#include <sys/stat.h>
#include <pthread.h>

pthread_mutex_t mutex_espacio_usuario = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_archivo_dump = PTHREAD_MUTEX_INITIALIZER;


//Buscar un proceso en la lista global por su PID
proceso_mem* buscar_proceso_por_pid(int pid) {
    pthread_mutex_lock(&acc_lista_proc);
    proceso_mem* p = NULL;
    for (int i = 0; i < list_size(lista_procesos); i++) {
        p = list_get(lista_procesos, i);
        if (p->pid == pid){
            pthread_mutex_unlock(&acc_lista_proc);
            return p;
        }
    }
    pthread_mutex_unlock(&acc_lista_proc);
    return NULL;
}

//Atiende un pedido de lectura de memoria de usuario, devuelve un buffer con lo leido
void manejo_leer_memoria(int socket_cliente, t_log* logger, t_paquete* paquete){
    int pid;
    uint32_t direccion_fisica;
    int tamanio;

    int offset = 0;
    memcpy(&pid, paquete->buffer->stream + offset, sizeof(int));
    offset += sizeof(int);
    memcpy(&direccion_fisica, paquete->buffer->stream + offset, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(&tamanio, paquete->buffer->stream + offset, sizeof(int));
    
    proceso_mem* proc = buscar_proceso_por_pid(pid);
    if(!proc){ // tear down
        int fail = -1;
        send(socket_cliente, &fail, sizeof(int), 0);
        log_error(logger, "No se encontro el proceso PID %d para leer memoria", pid);
        return;
    }
    if(tamanio < 0){ //ear down
        int fail = -2;
        send(socket_cliente, &fail, sizeof(int), 0);
        log_error(logger, "Tamanio de acceso invalido para PID %d: %d", proc->pid, tamanio);
        return;
    }
    if(direccion_fisica + tamanio > TAM_MEMORIA){ //tear down
        int fail = -3;
        send(socket_cliente, &fail, sizeof(int), 0);
        log_error(logger, "Lectura fuera de los limites de la memoria para PID %d", proc->pid);
        return; 
    }
    char* buffer = malloc(tamanio);
    
    pthread_mutex_lock(&mutex_espacio_usuario); // Bloquear el mutex antes de acceder a la memoria compartida
    void* origen = espacio_usuario + direccion_fisica;
    memcpy(buffer, origen, tamanio);
    pthread_mutex_unlock(&mutex_espacio_usuario); // Desbloquear el mutex después de completar la operación


    usleep(RETARDO_MEMORIA * 1000);

    t_paquete* paqueteEnviado = crear_paquete(READ);
    agregar_a_paquete(paqueteEnviado, &tamanio, sizeof(int));
    agregar_a_paquete(paqueteEnviado, buffer, tamanio);
    enviar_paquete(paqueteEnviado, socket_cliente);
    eliminar_paquete(paqueteEnviado);

    free(buffer);

    inc_lecturas_memoria(proc->metricas);
    log_info(logger, "## PID: %d - Lectura - Dir. Física: %d - Tamaño: %d", pid, direccion_fisica, tamanio);

}

//Atiende un pedido de escritura de memoria de usuario, devuelve un ok
void manejo_escribir_memoria(int socket_cliente, t_log* logger, t_paquete* paquete){
    int pid;
    uint32_t direccion_fisica;
    int tamanio;

    int offset = 0;
    memcpy(&pid, paquete->buffer->stream + offset, sizeof(int));
    offset += sizeof(int);
    memcpy(&direccion_fisica, paquete->buffer->stream + offset, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    memcpy(&tamanio, paquete->buffer->stream + offset, sizeof(int));
    offset += sizeof(int);
    
    proceso_mem* proc = buscar_proceso_por_pid(pid);
    if(!proc){ //tear down
        int fail = -1;
        send(socket_cliente, &fail, sizeof(int), 0);
        log_error(logger, "No se encontro el proceso PID %d para escribir memoria", pid);
        return;
    }

    if(tamanio < 0){ //tear down
        int fail = -2;
        send(socket_cliente, &fail, sizeof(int), 0);
        log_error(logger, "Tamanio de acceso invalido para PID %d: %d", proc->pid, tamanio);
        return;
    }
    if(direccion_fisica + tamanio > TAM_MEMORIA){ //tear down
        int fail = -3;
        send(socket_cliente, &fail, sizeof(int), 0);
        log_error(logger, "Escritura fuera de los limites de la memoria para PID %d", proc->pid);
        return; 
    }

    char* buffer = malloc(tamanio);
    memcpy(buffer, paquete->buffer->stream + offset, tamanio);

    pthread_mutex_lock(&mutex_espacio_usuario); // Bloquear el mutex antes de acceder a la memoria compartida
    void* destino = espacio_usuario + direccion_fisica;
    memcpy(destino, buffer, tamanio);
    pthread_mutex_unlock(&mutex_espacio_usuario); // Desbloquear el mutex después de completar la operación
    usleep(RETARDO_MEMORIA * 1000);

    int ok = 0;
    send(socket_cliente, &ok, sizeof(int), 0);
    

    free(buffer);
    inc_escrituras_memoria(proc->metricas);
    log_info(logger, "## PID: %d - Escritura - Dir. Física: %d - Tamaño: %d", 
            pid, direccion_fisica, tamanio);
}

//Atiende un pedido de memory dump para un proceso
void manejo_memory_dump(int socket_cliente, t_log* logger, t_paquete* paquete){
    int pid;
    int offset = 0;
    memcpy(&pid, paquete->buffer->stream + offset, sizeof(int));
    offset += sizeof(int);
    
    proceso_mem* proc = buscar_proceso_por_pid(pid);
    if(!proc){ //tear dwn
        int fail = -1;
        send (socket_cliente, &fail, sizeof(int), 0);
        log_error(logger, "No se encontro el proceso PID %d para realizar memory dump", pid);
        return;
    }
    
    int cantidad_paginas = 1;

    for (int i = 0; i < CANTIDAD_NIVELES; i++){
        cantidad_paginas *= ENTRADAS_POR_TABLA;
    }

    int paginas_a_dumpear;
    
    pthread_mutex_lock(&proc->mutex_proc);
    if (proc->cantidad_paginas < cantidad_paginas){
        paginas_a_dumpear = proc->cantidad_paginas;
    } else {
        paginas_a_dumpear = cantidad_paginas;
    }
    pthread_mutex_unlock(&proc->mutex_proc);

    time_t now = time(NULL);
    char timestamp[32];
    strftime(timestamp, sizeof(timestamp), "%Y%m%d%H%M%S", localtime(&now));
    char filename [256];
    snprintf(filename, sizeof(filename), "%s/%d_%s.dmp", DUMP_PATH, pid, timestamp);

    mkdir(DUMP_PATH, 0777);
    FILE * dump = fopen(filename, "wb");
    if(!dump){ //tear odwn
        int fail = -2;
        send(socket_cliente, &fail, sizeof(int), 0);
        log_error(logger, "No se pudo crear el archivo dump para PID %d", pid);
        return;
    }

    pthread_mutex_lock(&mutex_archivo_dump);
    for (int i = 0; i < paginas_a_dumpear; i++){

        pthread_mutex_lock(&proc->mutex_proc);
        int marcos_asignados = proc->marcos_asignados[i];
        pthread_mutex_unlock(&proc->mutex_proc);

        pthread_mutex_lock(&mutex_espacio_usuario);
        int marco = marcos_asignados;

        if(marco >=0){
            void* origen = espacio_usuario + (marco * TAM_PAGINA);
            fwrite(origen, 1, TAM_PAGINA, dump);
        } else {
            char vacio[TAM_PAGINA];
            memset(vacio, 0, TAM_PAGINA);
            fwrite(vacio, 1, TAM_PAGINA, dump);
        }
        pthread_mutex_unlock(&mutex_espacio_usuario);
    }
    pthread_mutex_unlock(&mutex_archivo_dump);
    
    fclose(dump);
    int ok = 0;
    send(socket_cliente, &ok, sizeof(int), 0);
    log_info(logger, "## PID: %d - Memory Dump solicitado", pid);

}



//le pasa a cpu el marco que precisa
void manejo_solicitud_marco(int socket_cliente, t_log* logger, t_paquete* paquete){
    solicitud_marco_memoria_t solicitud; //tiene el pid del proceso y donde se encuentra el indice de cada pagina
    int offset = 0;

    pthread_mutex_lock(&mutex_bitmap_marcos);

    memcpy(&solicitud.pid, paquete->buffer->stream+offset, sizeof(int));
    offset +=sizeof(int);

    if(CANTIDAD_NIVELES == 1){
        memcpy(&solicitud.pagina_nivel_1, paquete->buffer->stream+offset, sizeof(int));
        offset +=sizeof(int);
        log_info(logger, "## Inicio traducción de dirección - PID: %d - Índices: [%d]", 
             solicitud.pid, solicitud.pagina_nivel_1);
    } else if (CANTIDAD_NIVELES == 2){
        memcpy(&solicitud.pagina_nivel_1, paquete->buffer->stream+offset, sizeof(int));
        offset +=sizeof(int);
        memcpy(&solicitud.pagina_nivel_2, paquete->buffer->stream+offset, sizeof(int));
        offset +=sizeof(int);        
        log_info(logger, "## Inicio traducción de dirección - PID: %d - Índices: [%d,%d]", 
             solicitud.pid, solicitud.pagina_nivel_1, solicitud.pagina_nivel_2);
    } else if (CANTIDAD_NIVELES == 3){
        memcpy(&solicitud.pagina_nivel_1, paquete->buffer->stream+offset, sizeof(int));
        offset +=sizeof(int);
        memcpy(&solicitud.pagina_nivel_2, paquete->buffer->stream+offset, sizeof(int));
        offset +=sizeof(int);
        memcpy(&solicitud.pagina_nivel_3, paquete->buffer->stream+offset, sizeof(int));
        offset +=sizeof(int);        
        log_info(logger, "## Inicio traducción de dirección - PID: %d - Índices: [%d,%d,%d]", 
             solicitud.pid, solicitud.pagina_nivel_1, solicitud.pagina_nivel_2, solicitud.pagina_nivel_3);
    }

    pthread_mutex_unlock(&mutex_bitmap_marcos);
    
    //busca el proceso que se pide (por pid)
    proceso_mem* proc = buscar_proceso_por_pid(solicitud.pid);
    if(!proc){ //tear down
        int fail = -1;
        send(socket_cliente, &fail, sizeof(int), 0);
        log_error(logger, "No se encontró el proceso PID %d para solicitud de marco", solicitud.pid);
        return;
    }
    
    //agarra la tabla raiz del proceso

    pthread_mutex_lock(&proc->mutex_proc);
    tabla_paginas* tabla_actual = proc->tabla_principal;
    pthread_mutex_unlock(&proc->mutex_proc);

    if (!tabla_actual) { //tear down
        int fail = -2;
        send(socket_cliente, &fail, sizeof(int), 0);
        log_error(logger, "Tabla principal es NULL para PID %d", solicitud.pid);
        return;
    }
    
    //vector de indices ordenado
    int indices[CANTIDAD_NIVELES];

    pthread_mutex_lock(&mutex_bitmap_marcos);
    indices[0] = solicitud.pagina_nivel_1;
    if(CANTIDAD_NIVELES > 1) indices[1] = solicitud.pagina_nivel_2;
    if(CANTIDAD_NIVELES > 2) indices[2] = solicitud.pagina_nivel_3;
    pthread_mutex_unlock(&mutex_bitmap_marcos);
    
    //por cada nivel de la estructura...
    for (int nivel = 0; nivel < CANTIDAD_NIVELES; nivel++) {
        int indice = indices[nivel];
        
        //que no se pase del indice
        if (indice < 0 || indice >= ENTRADAS_POR_TABLA) { //tear down
            int fail = -3;
            send(socket_cliente, &fail, sizeof(int), 0);
            log_error(logger, "Índice fuera de rango en nivel %d: %d para PID %d", nivel, indice, solicitud.pid);
            return;
        }
        
        //que la entrada no sea null
        
        pthread_mutex_lock(&mutex_tablas_paginas);
        if (!tabla_actual->entradas[indice]) { //tear down
            int fail = -4;
            send(socket_cliente, &fail, sizeof(int), 0);
            log_error(logger, "Entrada NULL en nivel %d, índice %d para PID %d", nivel, indice, solicitud.pid);
            return;
        }
        pthread_mutex_unlock(&mutex_tablas_paginas);
        
        usleep(RETARDO_MEMORIA * 1000);
        
        pthread_mutex_lock(&proc->mutex_proc);
        inc_lecturas_memoria(proc->metricas);
        pthread_mutex_unlock(&proc->mutex_proc);
        
        log_info(logger, "## Acceso Tabla Nivel %d - PID: %d - Índice: %d - Retardo: %dms", 
                 nivel, solicitud.pid, indice, RETARDO_MEMORIA);
        
        //si es nivel final, la entrada es entrada_tabla_pag* y tenemos la entrada con la data (nivel 2)
        if (nivel == CANTIDAD_NIVELES - 1) {
            entrada_tabla_pag* entrada = (entrada_tabla_pag*)tabla_actual->entradas[indice];
            if (!entrada->presente) { //tera down
                int fail = -5;
                send(socket_cliente, &fail, sizeof(int), 0);
                if(CANTIDAD_NIVELES == 1){
                    log_error(logger, "Pagina no presente en memoria para PID %d (indice: %d)", solicitud.pid, solicitud.pagina_nivel_1);
                } else if (CANTIDAD_NIVELES == 2){
                    log_error(logger, "Pagina no presente en memoria para PID %d (indices: %d,%d)", solicitud.pid, solicitud.pagina_nivel_1, 
                        solicitud.pagina_nivel_2);
                } else if (CANTIDAD_NIVELES == 3){
                    log_error(logger, "Pagina no presente en memoria para PID %d (indices: %d,%d,%d)", 
                             solicitud.pid, solicitud.pagina_nivel_1, solicitud.pagina_nivel_2, solicitud.pagina_nivel_3);
                } else {
                    log_error(logger, "que haces aca flaco no deberias haber llegado aca");
                }
                return;
            }
            
            //calcula la DF con los datos hallados
            pthread_mutex_lock(&mutex_tablas_paginas);
            uint32_t direccion_fisica = entrada->frame * TAM_PAGINA;
            pthread_mutex_unlock(&mutex_tablas_paginas);
            
            t_paquete* paqueteEnviado = crear_paquete(SOLICITUD_MARCO_MEMORIA);
            agregar_a_paquete(paqueteEnviado, &entrada->frame, sizeof(uint32_t));
            enviar_paquete(paqueteEnviado, socket_cliente);
            eliminar_paquete(paqueteEnviado);
            
            log_info(logger, "## Traducción completada - PID: %d - Niveles accedidos: %d - Marco: %d - Dir. Física: %d", 
                     solicitud.pid, CANTIDAD_NIVELES, entrada->frame, direccion_fisica);
            return;
        } else {
            //no es nivel final, la entrada es tabla_paginas* (hay que avanzar un nivel)
            pthread_mutex_lock(&mutex_tablas_paginas);
            tabla_actual = (tabla_paginas*)tabla_actual->entradas[indice];
            pthread_mutex_unlock(&mutex_tablas_paginas);
        }
    }
    
    //si no se llego a nada, hay error
    int fail = -6;     //tear down
    send(socket_cliente, &fail, sizeof(int), 0);
    log_error(logger, "Error navegando estructura multinivel para PID %d", solicitud.pid);
}
