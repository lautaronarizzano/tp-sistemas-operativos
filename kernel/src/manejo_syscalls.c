#include "./include/estructuras.h"
#include <unistd.h>
#include <utils/protocolo.h>
#include <kernel.h>
#include "../../utils/src/utils/manejo_pcb.c"
extern pthread_mutex_t mutex_cola_bloqueados;
extern sem_t nuevo_io;
extern t_list* lista_cpus;
extern pcb_t** procesos_en_ejecucion;
extern pthread_t toqueteando_pcbs;

void* atender_syscall(t_syscall* syscall) {
    pcb_t* pcb;//= malloc(sizeof(pcb_t));
    switch (syscall->tipo) {
        case INIT_PROC_SYS:
            //log_info(kernel_log, "pcb se crea con el nombre %s",syscall->nombre_archivo );
            pcb = crear_pcb( syscall->tamanio,syscall->nombre_archivo);
            //pcb = buscar_pcb_por_pid(syscall->pid);
            //pcb->pc = syscall->pc;

            //cambiar_estado(pcb, READY);
            //sem_post(&sem_corto_plazo);
            //sem_post(&sem_largo_plazo);
            
            break;

        case EXIT_SYS:
            pcb = buscar_pcb_por_pid(syscall->pid);

            if(!pcb){
                log_warning(kernel_log, "No se encontró el proceso con PID %d", syscall->pid);
                return;
            }

            pthread_mutex_lock(&pcb->mutex);
            pcb->pc = syscall->pc;
            pthread_mutex_unlock(&pcb->mutex);
            
            
            cambiar_estado(pcb, EXIT);
            
            
            // Limpiar procesos_en_ejecucion para este proceso
            pthread_mutex_lock(&mutex_lista_cpus);
            
            for(int i = 0; i < list_size(lista_cpus); i++) {
                
                pthread_mutex_lock(&mutex_exec[i]);
                
                if(procesos_en_ejecucion[i] != NULL && procesos_en_ejecucion[i]->pid == syscall->pid) {
                    
                    procesos_en_ejecucion[i] = NULL;
                    pthread_mutex_unlock(&mutex_exec[i]);
                    break;
                    
                }
                
                pthread_mutex_unlock(&mutex_exec[i]);
            }
            
            pthread_mutex_unlock(&mutex_lista_cpus);

            
            
            log_info(kernel_log, "## Proceso %d finalizado por syscall EXIT", syscall->pid);
            
            finalizar_proceso(syscall->pid);
            
            //pthread_mutex_lock(&mutex_cola_bloqueados);
            //pthread_mutex_lock(&toqueteando_pcbs);
            destruir_pcb(pcb);
            //pthread_mutex_unlock(&toqueteando_pcbs);
            //pthread_mutex_unlock(&mutex_cola_bloqueados);
            
            sem_post(&sem_corto_plazo);
            sem_post(&sem_largo_plazo); // Despertar al planificador de largo plazo
            //loguear_metricas_estado(buscar_pcb_por_pid(syscall->pid));
            break;

        case IO_SYS:
            // Manejar la solicitud de IO
            dispositivo_io_t* dispositivo = buscar_dispositivo_io_por_nombre(dispositivos_io, syscall->dispositivo);
            if(!dispositivo){
                log_info(kernel_log,"no existe dipositivo io");
               // pthread_mutex_lock(&mutex_cola_bloqueados);

                finalizar_proceso_por_io(syscall->pid);


                while(!list_is_empty(lista_io_en_espera)){
                    t_io_request* req = list_remove(lista_io_en_espera,0);
                    finalizar_proceso_por_io(req->pcb->pid);
                    //destruir_io_request(req);
                }

               // pthread_mutex_unlock(&mutex_cola_bloqueados);
                break;
            }
            //log_info(kernel_log, "mira flaco pid - %d |pc -%d| disp %s - dur %d | %d no joda punieta  \n",  syscall->pid,syscall->pc, syscall->dispositivo, syscall->duracion, dispositivo->socket_io);
            //buscar_pcb_por_pid(syscall->pid);
            manejar_solicitud_io(syscall->pid,syscall->pc, syscall->dispositivo, syscall->duracion, dispositivo->socket_io);
            break;
        
        case DUMP_MEMORY_SYS: {
            syscall_dump_memory(syscall->pid, syscall->pc);
            break;
        }
        case INTERRUPCION:{
            pcb_t* pcb = buscar_pcb_por_pid(syscall->pid);

            if(!pcb){
                log_warning(kernel_log, "No se encontró el proceso con PID %d", syscall->pid);
                return;
            }

            if (pcb != NULL) {
            pthread_mutex_lock(&pcb->mutex);
            pcb->pc = syscall->pc;


            pthread_mutex_unlock(&pcb->mutex);
            
            cambiar_estado(pcb, READY);
            }

            break;
        }

        default:
            log_warning(kernel_log, "Syscall desconocida recibida");
            break;
    }

    destruir_syscall(syscall);
    return NULL;
}


void destruir_syscall(t_syscall* syscall) {
    if (!syscall) return;

    if (syscall->nombre_archivo)
        free(syscall->nombre_archivo);

    if (syscall->dispositivo)
        free(syscall->dispositivo);

    free(syscall);
}

t_syscall* recibir_syscall(int socket_cpu) {
    t_paquete* paquete = recibir_paquete_generico(socket_cpu);
    if (!paquete) return NULL;

    t_syscall* syscall = calloc(1, sizeof(t_syscall));
    int offset = 0;

    // El tipo de syscall es el op_code
    syscall->tipo = paquete->codigo_operacion;

    // Recibir PID (siempre está primero)
    memcpy(&syscall->pid, paquete->buffer->stream + offset, sizeof(int));
    offset += sizeof(int);
    
    memcpy(&syscall->pc, paquete->buffer->stream + offset, sizeof(int));
    offset += sizeof(int);

     // Actualizar el PC del PCB con el recibido

    switch (syscall->tipo) {
        case INIT_PROC_SYS: {
            // Recibir longitud y string archivo
            int len_archivo;
            memcpy(&len_archivo, paquete->buffer->stream + offset, sizeof(int));
            offset += sizeof(int);

            syscall->nombre_archivo = malloc(len_archivo);
            memcpy(syscall->nombre_archivo, paquete->buffer->stream + offset, len_archivo);
            offset += len_archivo;

            // Recibir tamaño
            memcpy(&syscall->tamanio, paquete->buffer->stream + offset, sizeof(int));
            offset += sizeof(int);
            break;
        }
        case IO_SYS: {
            // Recibir longitud y string dispositivo
            int len_disp;
            memcpy(&len_disp, paquete->buffer->stream + offset, sizeof(int));
            offset += sizeof(int);

            syscall->dispositivo = malloc(len_disp);
            memcpy(syscall->dispositivo, paquete->buffer->stream + offset, len_disp);
            offset += len_disp;

            // Recibir duración
            memcpy(&(syscall->duracion), paquete->buffer->stream + offset, sizeof(int));
            offset += sizeof(int);
            break;
        }
        case EXIT_SYS: {
            // Recibir PID ya se recibio
            break;
        }
        case DUMP_MEMORY_SYS: {
            // Recibir PID ya se recibio
            
            break;
        }
        case INTERRUPCION:{
            break;
        }
        default:
            log_error(kernel_log, "Syscall desconocida recibida");
            destruir_syscall(syscall);
            syscall = NULL;
            break;
    }

    eliminar_paquete(paquete);
    return syscall;
}


pcb_t* buscar_en_lista(t_list* lista, pthread_mutex_t* mutex, int pid) {
    pcb_t* resultado = NULL;
    pthread_mutex_lock(mutex);

    for (int i = 0; i < list_size(lista); i++) {
        pcb_t* pcb = list_get(lista, i);
        
        if (pcb->pid == pid) {
            resultado = pcb;
            break;
        }

    }

    pthread_mutex_unlock(mutex);
    return resultado;

}


pcb_t* buscar_pcb_por_pid(int pid) {
    pcb_t* pcb = NULL;

    // Buscar en listas
    if ((pcb = buscar_en_lista(cola_new,&mutex_cola_new ,pid))) return pcb;
    if ((pcb = buscar_en_lista(cola_ready,&mutex_cola_ready,pid))) return pcb;
    if ((pcb = buscar_en_lista(cola_exec,&mutex_cola_exec ,pid))) return pcb;
    if ((pcb = buscar_en_lista(cola_blocked,&mutex_cola_blocked, pid))) return pcb;
    //if ((pcb = buscar_en_lista(cola_exit,&mutex_cola_exit,pid))) return pcb;
    if ((pcb = buscar_en_lista(cola_susp_ready,&mutex_cola_susp_ready,pid))) return pcb;
    if ((pcb = buscar_en_lista(cola_susp_blocked,&mutex_cola_susp_blocked, pid))) return pcb;

    return NULL;
}

void finalizar_proceso_por_io(int pid) {
    // Buscar el PCB del proceso en las colas activas
    pcb_t* pcb = buscar_pcb_por_pid(pid);
    if (!pcb) {
        log_warning(kernel_log, "No se encontró el proceso con PID %d para finalizar.", pid);
        return;
    }
    //pthread_mutex_lock(&toqueteando_pcbs);

    // Cambiar el estado del proceso a EXIT o FINALIZADO
    cambiar_estado(pcb, EXIT);
    int resp_fin = finalizar_proceso(pid);
    destruir_pcb(pcb);
    
    //pthread_mutex_unlock(&toqueteando_pcbs);
    
    
    //log_warning(kernel_log, "PID (%d) FINALIZO PROCESOS RESPUESTA %d", pid, resp_fin);
    
    sem_post(&sem_largo_plazo); // Despertar al planificador de largo plazo
    sem_post(&sem_corto_plazo); // Despertar al planificador de corto plazo
    //remover_pcb_de_colas(pcb);
    // Avisar a Memoria (conexión efímera)

}



// void remover_pcb_de_colas(pcb_t* pcb) {
//     t_list* listas[] = {
//         cola_new,
//         cola_ready,
//         cola_exec,
//         cola_blocked,
//         cola_susp_ready,
//         cola_susp_blocked,
//         cola_exit
//     };
//     pthread_mutex_t* mutexes[] = {
//         &mutex_cola_new,
//         &mutex_cola_ready,
//         &mutex_cola_exec,
//         &mutex_cola_blocked,
//         &mutex_cola_susp_ready,
//         &mutex_cola_susp_blocked,
//         &mutex_cola_exit
//     };
//     int num_listas = sizeof(listas) / sizeof(listas[0]);

//     for (int l = 0; l < num_listas; l++) {
        
//         t_list* lista = listas[l];
        
//         pthread_mutex_t* mutex = mutexes[l];
        
//         int index = -1;
        
//         pthread_mutex_lock(mutex);

//         for (int i = 0; i < list_size(lista); i++) {
//             pcb_t* pcb_de_lista = list_get(lista,i);
//             if (pcb_de_lista->pid == pcb->pid) {
//                 index = i;
//                 break;
//             }

//         }
//         //pthread_mutex_unlock(mutex);
//         //pthread_mutex_lock(mutex);
//         if (index != -1) {
//             list_remove(lista, index);
//             // No break: si el PCB está en más de una lista, lo elimina de todas
//         }
//         pthread_mutex_unlock(mutex);
//     }
// }

// FIX: en remover_pcb_de_colas
void remover_pcb_de_colas(pcb_t* pcb) {
    t_list* listas[] = {
        cola_new,
        cola_ready,
        cola_exec,
        cola_blocked,
        cola_susp_ready,
        cola_susp_blocked,
        
    };
    pthread_mutex_t* mutexes[] = {
        &mutex_cola_new,
        &mutex_cola_ready,
        &mutex_cola_exec,
        &mutex_cola_blocked,
        &mutex_cola_susp_ready,
        &mutex_cola_susp_blocked,
        
    };
    int num_listas = sizeof(listas) / sizeof(listas[0]);

    for (int l = 0; l < num_listas; l++) {
        t_list* lista = listas[l];
        pthread_mutex_t* mutex = mutexes[l];

        pthread_mutex_lock(mutex);
        for (int i = 0; i < list_size(lista); i++) {
            pcb_t* pcb_de_lista = list_get(lista, i);
            if (pcb_de_lista->pid == pcb->pid) {
                list_remove(lista, i);
                break; // Solo puede estar en una lista al mismo tiempo
            }
        }
        pthread_mutex_unlock(mutex);
    }
}

void manejar_solicitud_io(int pid,int pc, char* dispositivo, int duracion, int socket_io) {
    pcb_t* pcb = buscar_pcb_por_pid(pid);
    
    if (!pcb) {
        log_warning(kernel_log, "No se encontró el proceso con PID %d para IO.", pid);
        return;
    }


    // 1. Validar que el dispositivo exista
    if (!io_existe(dispositivo)) {
        log_warning(kernel_log, "Dispositivo IO '%s' no existe. Proceso %d finaliza.", dispositivo, pid);
       // pthread_mutex_lock(&mutex_cola_bloqueados);
        finalizar_proceso_por_io(pid);
        //pthread_mutex_unlock(&mutex_cola_bloqueados);
        return;
    }
    
    pthread_mutex_lock(&pcb->mutex);
    pcb->pc=pc;
    pcb->tiempo_io= duracion;
    pthread_mutex_unlock(&pcb->mutex);
  
    // 2. Cambiar estado y encolar en la cola del dispositivo
    cambiar_estado(pcb, BLOCKED);
    sem_post(&sem_corto_plazo);


    //buscar_dispositivo_por_socket(socket_io); // Asegúrate de que el dispositivo esté inicializado

    io_encolar_proceso(dispositivo, pcb, duracion);

    //log_info(kernel_log, " PID - (%d) - Proceso bloqueado por IO en %s durante %d ms", pid, dispositivo, duracion);

    // 3. Si el dispositivo está libre, enviar la petición al módulo IO
    if (io_libre(dispositivo)) {
        //log_info(kernel_log, "pase el dispositivo %s", dispositivo);
        sem_post(&nuevo_io);
        log_info("## (%d) - Bloqueado por IO: <%s>", pid, dispositivo);
    }

    //recibir_fin_io(socket_io,pid);
}

// Busca si existe el dispositivo IO por nombre
bool io_existe(char* nombre) {
    pthread_mutex_lock(&mutex_dispositivos_io);
    for (int i = 0; i < list_size(dispositivos_io); i++) {
        dispositivo_io_t* disp = list_get(dispositivos_io, i);
        if (strcmp(disp->nombre, nombre) == 0){
            pthread_mutex_unlock(&mutex_dispositivos_io);
            return true;
        }
    }
    pthread_mutex_unlock(&mutex_dispositivos_io);
    return false;
}

// Devuelve el puntero al dispositivo IO por nombre
dispositivo_io_t* obtener_dispositivo_io(char* nombre) {
    pthread_mutex_lock(&mutex_dispositivos_io);
    for (int i = 0; i < list_size(dispositivos_io); i++) {
        dispositivo_io_t* disp = list_get(dispositivos_io, i);
        if (strcmp(disp->nombre, nombre) == 0) {
            pthread_mutex_unlock(&mutex_dispositivos_io);
            return disp;
        }
    }
    pthread_mutex_unlock(&mutex_dispositivos_io);
    return NULL;
}

// Encola el proceso en la cola del dispositivo y guarda la duración
void io_encolar_proceso(char* nombre, pcb_t* pcb, int duracion) {
    dispositivo_io_t* disp = obtener_dispositivo_io(nombre);
    if (!disp) return;

    t_io_request* req = malloc(sizeof(t_io_request));
    req->pcb = pcb;
    strncpy(req->dispositivo, nombre, sizeof(req->dispositivo));
    req->dispositivo[sizeof(req->dispositivo) - 1] = '\0';
    req->duracion = duracion;

    pthread_mutex_lock(&mutex_cola_bloqueados);
    list_add(lista_io_en_espera, req);
    pthread_mutex_unlock(&mutex_cola_bloqueados);

    return;
}


// Devuelve true si el dispositivo está libre
bool io_libre(char* nombre) {
    dispositivo_io_t* disp = obtener_dispositivo_io(nombre);
    if (!disp) return false;
    return !disp->ocupado;
}



// Busca el dispositivo IO por su socket
dispositivo_io_t* buscar_dispositivo_por_socket(int socket_io) {
    pthread_mutex_lock(&mutex_dispositivos_io);
    for (int i = 0; i < list_size(dispositivos_io); i++) {
        dispositivo_io_t* disp = list_get(dispositivos_io, i);
        if (disp->socket_io == socket_io) {
            pthread_mutex_unlock(&mutex_dispositivos_io);
            return disp;
        }
    }
    pthread_mutex_unlock(&mutex_dispositivos_io);
    return NULL;
}


void syscall_dump_memory(int pid,int pc) {
    // Crear conexión efímera a Memoria
    int socket_memoria = crear_conexion(kernel_log, IP_MEMORIA, PUERTO_MEMORIA);
    op_code codigo=KERNEL;
    send(socket_memoria,&codigo,sizeof(op_code),0);

    pcb_t* pcb = buscar_pcb_por_pid(pid); 

    if(!pcb){
        log_warning(kernel_log, "No se encontró el proceso con PID %d", pid);
        return;
    }


    if (socket_memoria == -1) {
        log_error(kernel_log, "No se pudo conectar a Memoria para DUMP_MEMORY");
        cambiar_estado(pcb, EXIT);
        
        sem_post(&sem_largo_plazo); // Despertar al planificador de largo plazo
        finalizar_proceso(pid);
        return;
    }

    // Armar y enviar el paquete de DUMP_MEMORY
    t_paquete* paquete = crear_paquete(DUMP_MEMORY_SYS);
    agregar_a_paquete(paquete, &pid, sizeof(int));
    enviar_paquete(paquete, socket_memoria);

    // Bloquear el proceso mientras espera la respuesta
    pthread_mutex_lock(&pcb->mutex);
    pcb->pc=pc;
    pthread_mutex_unlock(&pcb->mutex);

    cambiar_estado(pcb, BLOCKED);

    // Esperar respuesta de Memoria
    int respuesta = 0;
    ssize_t bytes_recibidos = recv(socket_memoria, &respuesta, sizeof(int), MSG_WAITALL);

    eliminar_paquete(paquete);
    close(socket_memoria);

    if (bytes_recibidos < 0) {
    log_error(kernel_log, "Error al recibir respuesta de Memoria para DUMP_MEMORY (PID=%d)", pid);
    cambiar_estado(pcb, EXIT);
    sem_post(&sem_largo_plazo); // Despertar al planificador de largo plazo
    finalizar_proceso(pid);
    log_info(kernel_log, "Dump de memoria fallido para PID=%d. Proceso finalizado.", pid);
    return;
    }

    if (respuesta == 0) {
        cambiar_estado(pcb, READY);
        //sem_post(&sem_corto_plazo); // Despertar al planificador de corto plazo
        log_info(kernel_log, "Dump de memoria exitoso para PID=%d", pid);
    } else {
        cambiar_estado(pcb, EXIT);
        sem_post(&sem_largo_plazo); // Despertar al planificador de largo plazo
        finalizar_proceso(pid);
        log_info(kernel_log, "Dump de memoria fallido para PID=%d. Proceso finalizado.", pid);
    }
}

dispositivo_io_t* buscar_dispositivo_io_por_nombre(t_list* dispositivos_io, char* nombre_buscado) {
    pthread_mutex_lock(&mutex_dispositivos_io);

    if(dispositivos_io == NULL) {
        pthread_mutex_unlock(&mutex_dispositivos_io);
        return;
    }

    for (int i = 0; i < list_size(dispositivos_io); i++) {
        dispositivo_io_t* dispositivo = list_get(dispositivos_io, i);
        if(!dispositivo) continue;
        if (strcmp(dispositivo->nombre, nombre_buscado) == 0) {
            pthread_mutex_unlock(&mutex_dispositivos_io);
            return dispositivo;
        }
    }
    pthread_mutex_unlock(&mutex_dispositivos_io);
    return NULL;
}

void* manejo_io(int socket_io){
    bool last_chance=false;
    while(1){
        sem_wait(&nuevo_io);


        pthread_mutex_lock(&mutex_cola_bloqueados);
        t_io_request* req = NULL; 

        if(!list_is_empty(lista_io_en_espera)){
        req = list_remove(lista_io_en_espera,0);
        }
        pthread_mutex_unlock(&mutex_cola_bloqueados);

        if (req == NULL) {
            continue; // o return, según la lógica
        }

        t_paquete* paquete = crear_paquete(IO_SYS);
        agregar_a_paquete(paquete, &req->pcb->pid, sizeof(int));
        agregar_a_paquete(paquete, &req->duracion, sizeof(int));
        enviar_paquete(paquete, socket_io);
        eliminar_paquete(paquete);


        t_paquete* paquete_recibido = recibir_paquete_generico(socket_io);

        if (!paquete_recibido){

            pthread_mutex_lock(&mutex_cola_bloqueados);

            finalizar_proceso_por_io(req->pcb->pid);
            //pthread_mutex_unlock(&mutex_cola_bloqueados);

            //destruir_io_request(req);

            dispositivo_io_t* dispositivo_io = buscar_dispositivo_por_socket(socket_io);

            pthread_mutex_lock(&mutex_dispositivos_io);
            list_remove_element(dispositivos_io , dispositivo_io);
            destruir_dispositivo_io(dispositivo_io);
            
            if(list_size(dispositivos_io)==0){
                last_chance=true;//terminar_programa();
            }

            //log_warning(kernel_log,"lista de espera %d",list_size(lista_io_en_espera));
            //pthread_mutex_lock(&mutex_cola_bloqueados);
            if(list_size(dispositivos_io)==0){ 
            while(!list_is_empty(lista_io_en_espera)){
                    t_io_request* req_extra = list_remove(lista_io_en_espera,0);
                    if(!req_extra) break;
                    finalizar_proceso_por_io(req_extra->pcb);
                    if(req_extra) destruir_io_request(req_extra);
                    //destruir_io_request(req);
            }
            }
            //log_warning(kernel_log,"lista de espera %d",list_size(lista_io_en_espera));

            // if(lista_io_en_espera != NULL) {
            //     list_destroy(lista_io_en_espera);
            // }
            pthread_mutex_unlock(&mutex_dispositivos_io);
            
            pthread_mutex_unlock(&mutex_cola_bloqueados);

            if(req) destruir_io_request(req);

            //dispositivo_io_t* dispostivo =buscar_dispositivo_por_socket(socket_io);
            break;
        } 

        int pid = 0;

        // Suponemos que el op_code es FIN_IO y solo se envía el PID
        if (paquete_recibido->codigo_operacion == FIN_IO) {
            memcpy(&pid, paquete_recibido->buffer->stream, sizeof(int));
            eliminar_paquete(paquete_recibido);
            } else {
            eliminar_paquete(paquete_recibido);
            destruir_io_request(req);
            break;
        }

        // Buscar el dispositivo por socket
        //dispositivo_io_t* disp = buscar_dispositivo_por_socket(socket_io);
        /*if (!disp) {
        eliminar_paquete(paquete);
        return;
        }*/

        // Pasar el proceso a READY
        pcb_t* pcb = buscar_pcb_por_pid(pid);

        if(!pcb) {
            destruir_io_request(req);
            log_warning(kernel_log, "No se encontró el proceso con PID %d", pid);
            continue;
        }
        
        pthread_mutex_lock(&pcb->mutex);
        if (pcb) {
            if(pcb->estado==BLOCKED){ 
            pthread_mutex_unlock(&pcb->mutex);

            //sem_post(&sem_corto_plazo); // Despertar al planificador de corto plazo
            log_info(kernel_log, "## (%d) finalizó IO y pasa a READY", pcb->pid);
            cambiar_estado(pcb, READY);
            //log_info(kernel_log, " (%d) Proceso desbloqueado por IO en %s", pid, req->dispositivo);
            destruir_io_request(req);
            }else if (pcb->estado==SUSP_BLOKED){
                
                pthread_mutex_unlock(&pcb->mutex);
                cambiar_estado(pcb, SUSP_READY);
                sem_post(&sem_largo_plazo);
               // log_info(kernel_log, " (%d) Proceso desbloqueado por IO en %s", pid, req->dispositivo);
                destruir_io_request(req);

            } else {
                pthread_mutex_unlock(&pcb->mutex);
                destruir_io_request(req);
            }

        }

    }
    if(last_chance){ 
    //sleep(5);
    sem_post(&sem_largo_plazo); 
    sem_post(&sem_corto_plazo);
    }
}

// void* manejo_io(int socket_io) {
//     while (1) {
//         sem_wait(&nuevo_io);

//         pthread_mutex_lock(&mutex_cola_bloqueados);
//         t_io_request* req = NULL;
//         if (!list_is_empty(lista_io_en_espera)) {
//             req = list_remove(lista_io_en_espera, 0);
//         }
//         pthread_mutex_unlock(&mutex_cola_bloqueados);

//         if (req == NULL) continue;

//         pcb_t* pcb = req->pcb;
//         if (!pcb) {
//             log_error(kernel_log, "[IO] Request sin PCB, se libera y se salta ciclo.");
//             destruir_io_request(req);
//             continue;
//         }

//         pthread_mutex_lock(&pcb->mutex);
//         int pid = pcb->pid;
//         log_info(kernel_log, "[IO] Atendiendo request: PID=%d, Disp=%s, Duración=%d ms", pid, req->dispositivo, req->duracion);
//         pthread_mutex_unlock(&pcb->mutex);

//         t_paquete* paquete = crear_paquete(IO_SYS);
//         agregar_a_paquete(paquete, &pid, sizeof(int));
//         agregar_a_paquete(paquete, &req->duracion, sizeof(int));
//         enviar_paquete(paquete, socket_io);
//         eliminar_paquete(paquete);

//         t_paquete* paquete_recibido = recibir_paquete_generico(socket_io);

//         if (!paquete_recibido) {
//             log_error(kernel_log, "[IO] Error recibiendo respuesta del IO. Finalizando proceso PID=%d", pid);

//             //pthread_mutex_lock(&mutex_cola_bloqueados);
//             finalizar_proceso_por_io(pid);
//             //pthread_mutex_unlock(&mutex_cola_bloqueados);

//             destruir_io_request(req);
//             continue;
//         }

//         if (paquete_recibido->codigo_operacion == FIN_IO) {
//             int pid_finalizado = 0;
//             if (paquete_recibido->buffer && paquete_recibido->buffer->stream)
//                 memcpy(&pid_finalizado, paquete_recibido->buffer->stream, sizeof(int));
//             else {
//                 log_error(kernel_log, "[IO] Paquete recibido sin buffer válido. Liberando recursos.");
//                 eliminar_paquete(paquete_recibido);
//                 destruir_io_request(req);
//                 continue;
//             }
//             pcb_t* pcb_finalizado = buscar_pcb_por_pid(pid_finalizado);

//             if (pcb_finalizado != NULL) {
//                 pthread_mutex_lock(&pcb_finalizado->mutex);
//                 int estado_finalizado = pcb_finalizado->estado;
//                 pthread_mutex_unlock(&pcb_finalizado->mutex);
//                 if (estado_finalizado == SUSP_BLOKED) {
//                     cambiar_estado(pcb_finalizado, SUSP_READY);
//                     sem_post(&sem_largo_plazo);
//                     log_info(kernel_log, "[IO] Proceso PID=%d finalizó IO y pasa a SUSP_READY.", pid_finalizado);
//                 } else {
//                     cambiar_estado(pcb_finalizado, READY);
//                     log_info(kernel_log, "[IO] Proceso PID=%d finalizó IO y pasa a READY.", pid_finalizado);
//                 }
//             } else {
//                 log_warning(kernel_log, "[IO] No se encontró PCB para PID=%d tras finalizar IO.", pid_finalizado);
//             }
//         } else {
//             log_error(kernel_log, "[IO] Código de operación inesperado: %d", paquete_recibido->codigo_operacion);
//         }

//         destruir_io_request(req);
//         eliminar_paquete(paquete_recibido);
//     }
// }

void destruir_dispositivo_io(dispositivo_io_t* disp) {
    free(disp->nombre);
    close(disp->socket_io);
    list_destroy_and_destroy_elements(disp->cola_bloqueados, free);
    free(disp);
}

void destruir_io_request(t_io_request* req) {
    if(req) free(req);
}


void destruir_pcb(pcb_t* proceso){  
    if(!proceso) return;

    // Tomá el lock antes de liberar recursos internos
    pthread_mutex_lock(&proceso->mutex);

    if(proceso->nombre_archivo) free(proceso->nombre_archivo);

    if(proceso->temporizador_rafaga_actual) temporal_destroy(proceso->temporizador_rafaga_actual);

    for(int i=0; i<7; i++) {
        if(proceso->mt[i]) temporal_destroy(proceso->mt[i]);
    }

    pthread_mutex_unlock(&proceso->mutex);

    // Remové el PCB de todas las colas y requests (estas funciones NO deben usar el mutex del PCB después de destruirlo)
    remover_pcb_de_colas(proceso);
    remover_requests_io_de_pcb(proceso);

    // Ahora es seguro destruir el mutex y liberar el PCB
    free(proceso);
}


void remover_requests_io_de_pcb(pcb_t* pcb) {
    // Suponiendo lista_io_en_espera es t_list* y t_io_request tiene campo pcb

    for (int i = 0; i < list_size(lista_io_en_espera); ) {
        t_io_request* req = list_get(lista_io_en_espera, i);
        if (req->pcb->pid == pcb->pid) {
            t_io_request* borrada = list_remove(lista_io_en_espera, i);
            destruir_io_request(borrada); // Libera la request (y no avanza i)
        } else {
            i++; // Solo avanza si no borra
        }
    }
}
