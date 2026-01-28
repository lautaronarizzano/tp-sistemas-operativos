#include "./include/estructuras.h"
#include <stdlib.h>
#include <stdio.h>
#include <kernel.h>
#include "../../utils/src/utils/manejo_pcb.h"
extern t_list* lista_cpus;
int pid_actual = 0;
extern char* ALGORITMO_CORTO_PLAZO;

extern pcb_t** procesos_en_ejecucion;
extern double rafaga_real;
extern pthread_mutex_t mutex_pid_actual;
extern pthread_mutex_t mutex_creacion_hilo;

extern int ESTIMACION_INICIAL;


pcb_t* crear_pcb(int tamanio,char* nombre_archivo) {
    
    pcb_t* nuevo_proceso = malloc(sizeof(pcb_t));
    nuevo_proceso->nombre_archivo = malloc(strlen(nombre_archivo)+1);

    pthread_mutex_lock(&mutex_pid_actual);
    nuevo_proceso->pid = pid_actual++;
    pthread_mutex_unlock(&mutex_pid_actual);

    nuevo_proceso->estado = NEW;
    strcpy(nuevo_proceso->nombre_archivo, nombre_archivo);
    nuevo_proceso->pc =0;
    memset(nuevo_proceso->me, 0, sizeof(nuevo_proceso->me));
    memset(nuevo_proceso->mt, 0, sizeof(nuevo_proceso->mt));
    for(int i=1;i<7;i++){
        nuevo_proceso->mt[i]=temporal_create();
        temporal_stop(nuevo_proceso->mt[i]);
    }

    
    nuevo_proceso->mt[NEW]=temporal_create();
    nuevo_proceso->tamanio = tamanio;
    nuevo_proceso->estimacion = ESTIMACION_INICIAL;
    nuevo_proceso->me[NEW]++;
    nuevo_proceso->estimacion_anterior = 0;
    nuevo_proceso->temporizador_rafaga_actual = temporal_create();
    temporal_stop(nuevo_proceso->temporizador_rafaga_actual);
    
    pthread_mutex_init(&nuevo_proceso->mutex,NULL);
    
    pthread_mutex_lock(&mutex_cola_new);
    list_add(cola_new, nuevo_proceso);
    pthread_mutex_unlock(&mutex_cola_new);

    log_info(kernel_log, "## (%d) Se crea el proceso - Estado: NEW", nuevo_proceso->pid);

    sem_post(&sem_largo_plazo);


    return nuevo_proceso;
}


char* estado_proceso_a_string(estado_proceso estado) {
    switch (estado) {
        case NEW: return "NEW";
        case READY: return "READY";
        case BLOCKED: return "BLOCKED";
        case EXEC: return "EXEC";
        case SUSP_BLOKED: return "SUSP_BLOKED";
        case SUSP_READY: return "SUSP_READY";
        case EXIT: return "EXIT";
        default: return "DESCONOCIDO";
    }
}

void cambiar_estado(pcb_t* pcb, estado_proceso nuevo_estado) {



            pthread_mutex_lock(&pcb->mutex);
            
            if(nuevo_estado == pcb->estado) {
                pthread_mutex_unlock(&pcb->mutex);
                return;
            }
            log_info(kernel_log, "## (%d) Pasa del estado %s al estado %s", pcb->pid, estado_proceso_a_string(pcb->estado), estado_proceso_a_string(nuevo_estado));
            
            
            int estado_anterior = pcb->estado;
            pcb->estado = nuevo_estado;
            pcb->me[nuevo_estado]++;
            if (pcb->mt[estado_anterior]) temporal_stop(pcb->mt[estado_anterior]);
            if (pcb->mt[nuevo_estado]) temporal_resume(pcb->mt[nuevo_estado]);
            pthread_mutex_unlock(&pcb->mutex);

    // Encolar en la nueva cola
    switch (nuevo_estado) {
        case NEW:
            pthread_mutex_lock(&mutex_cola_new);
            list_add(cola_new, pcb);
            pthread_mutex_unlock(&mutex_cola_new);
            break;

        case READY:

            pthread_mutex_lock(&mutex_cola_ready);
            list_add(cola_ready, pcb);
            pthread_mutex_unlock(&mutex_cola_ready);

            int cant_procesos_en_ejecucion = 0;
            
            //log_warning(kernel_log, "LSITA CPUUUUUUUUUUUUUUUS EN READYUYYYYYYY, %d", list_size(lista_cpus));
            
            pthread_mutex_lock(&mutex_lista_cpus);
            int tamanio_lista_cpus = list_size(lista_cpus);
            pthread_mutex_unlock(&mutex_lista_cpus);
            
            for(int i=0;i < tamanio_lista_cpus;i++){
                pthread_mutex_lock(&mutex_exec[i]);
                if(procesos_en_ejecucion[i] != NULL) cant_procesos_en_ejecucion++;
                pthread_mutex_unlock(&mutex_exec[i]);
            }
            //log_info(kernel_log, " (%d) - Cantidad de procesos en ejecución: %d", pcb->pid, cant_procesos_en_ejecucion);

            

            if(cant_procesos_en_ejecucion != 0) {
                
                evaluar_posible_desalojo(pcb);

            } 
            sem_post(&sem_corto_plazo);

            break;

        case BLOCKED:
            pthread_mutex_lock(&mutex_cola_blocked);
            list_add(cola_blocked, pcb);
            pthread_mutex_unlock(&mutex_cola_blocked);


            pthread_t hilo_mediano;


            pthread_mutex_lock(&mutex_creacion_hilo);
            pthread_create(&hilo_mediano, NULL, mediano_plazo, pcb);
            pthread_detach(&hilo_mediano);
            pthread_mutex_unlock(&mutex_creacion_hilo);
            break;

        case SUSP_READY:
            pthread_mutex_lock(&mutex_cola_susp_ready);
            list_add(cola_susp_ready, pcb);  
            pthread_mutex_unlock(&mutex_cola_susp_ready);
            break;           
        
        case SUSP_BLOKED:
            pthread_mutex_lock(&mutex_cola_susp_blocked);
            list_add(cola_susp_blocked, pcb);
            pthread_mutex_unlock(&mutex_cola_susp_blocked);
            break;
        case EXIT:
                      
            /*pthread_mutex_lock(&mutex_cola_exit);
            list_add(cola_exit, pcb);
            pthread_mutex_unlock(&mutex_cola_exit);*/

            loguear_metricas_estado(pcb);

            break;

        case EXEC:
            pthread_mutex_lock(&pcb->mutex);
            temporal_stop(pcb->temporizador_rafaga_actual);
            temporal_destroy(pcb->temporizador_rafaga_actual);
            pcb->temporizador_rafaga_actual = temporal_create();
            pthread_mutex_unlock(&pcb->mutex);


            pthread_mutex_lock(&mutex_cola_exec);
            list_add(cola_exec, pcb);
            pthread_mutex_unlock(&mutex_cola_exec);
            break;
    }

    
}

bool finalizar_proceso(int pid) {
    // Crear conexión efímera a Memoria
    int socket_memoria = crear_conexion(kernel_log ,IP_MEMORIA, PUERTO_MEMORIA);
    if (socket_memoria == -1) return false;
    op_code codigo=KERNEL;
    send(socket_memoria,&codigo,sizeof(op_code),0);
    // Armar y enviar el paquete de finalización
    t_paquete* paquete = crear_paquete(FIN_PROC_SYS);
    agregar_a_paquete(paquete, &pid, sizeof(int));
    enviar_paquete(paquete, socket_memoria);

    // Esperar respuesta de Memoria
    int respuesta = 0;
    recv(socket_memoria, &respuesta, sizeof(int), MSG_WAITALL);

    eliminar_paquete(paquete);
    close(socket_memoria); // Cerrar la conexión efímera

    log_info(kernel_log,  "## (%d) - Finaliza el proceso", pid);

    return respuesta == 1;
}

void* loguear_metricas_estado(pcb_t* pcb) {
    pthread_mutex_lock(&pcb->mutex);
    log_info(kernel_log,
        "## %d - Métricas de estado: NEW (%d) (%ld), READY (%d) (%ld), "
        "BLOCKED (%d) (%ld), EXEC (%d) (%ld), SUSP_BLOKED (%d) (%ld), "
        "SUSP_READY (%d) (%ld), EXIT (%d) (%ld)",
        pcb->pid,
        pcb->me[0], temporal_gettime(pcb->mt[0]),
        pcb->me[1], temporal_gettime(pcb->mt[1]),
        pcb->me[2], temporal_gettime(pcb->mt[2]),
        pcb->me[3], temporal_gettime(pcb->mt[3]),
        pcb->me[4], temporal_gettime(pcb->mt[4]),
        pcb->me[5], temporal_gettime(pcb->mt[5]),
        pcb->me[6], temporal_gettime(pcb->mt[6])
    );
    pthread_mutex_unlock(&pcb->mutex);   
    return NULL;
}


void evaluar_posible_desalojo(pcb_t* nuevo_pcb) {
    if (strcmp(ALGORITMO_CORTO_PLAZO, "SRT") != 0) return;

    int estimacion_mayor = -1;
    int cpu_elegida = -1;
    int socket_interrupt_cpu;
    pcb_t* ejecutando;

//1) para cada CPU, calcula el tiempo restante
    pthread_mutex_lock(&mutex_lista_cpus);
    for (int i = 0; i < list_size(lista_cpus); i++) {
        pthread_mutex_lock(&mutex_exec[i]);

            ejecutando = procesos_en_ejecucion[i];
            if(!ejecutando){

            pthread_mutex_unlock(&mutex_exec[i]);
            pthread_mutex_unlock(&mutex_lista_cpus);
            return;
        }


        pthread_mutex_lock(&ejecutando->mutex);
        int tiempo_rafaga_actual = temporal_gettime(ejecutando->temporizador_rafaga_actual);
        int  estimacion_restante = ejecutando->estimacion - tiempo_rafaga_actual;
        pthread_mutex_unlock(&ejecutando->mutex);


        if(estimacion_restante < 0) {
            estimacion_restante = 0;
            //ejecutando->estimacion =0;
        }

            
        if (estimacion_restante > estimacion_mayor) {
            estimacion_mayor = estimacion_restante;
            cpu_elegida = i;
        }

        pthread_mutex_unlock(&mutex_exec[i]);
    }
    pthread_mutex_unlock(&mutex_lista_cpus);

    
//2) su el nuevo tieen menor estimacion que el mayor, interrumpe


    pthread_mutex_lock(&nuevo_pcb->mutex);
    bool estimacion_menor_a_la_mayor = nuevo_pcb->estimacion < estimacion_mayor;
    pthread_mutex_unlock(&nuevo_pcb->mutex);


    if (cpu_elegida != -1 && estimacion_menor_a_la_mayor) {
        // Obtener el PID del proceso que está ejecutando en la CPU elegida
        pthread_mutex_lock(&mutex_exec[cpu_elegida]);
        int pid_a_desalojar = (procesos_en_ejecucion[cpu_elegida] != NULL) ? 
                             procesos_en_ejecucion[cpu_elegida]->pid : -1;
        pthread_mutex_unlock(&mutex_exec[cpu_elegida]);
        
        if (pid_a_desalojar != -1) {
            log_info(kernel_log, "## %d - Desalojado por algoritmo SJF/SRT", pid_a_desalojar);
            pthread_mutex_lock(&mutex_lista_cpus);
            cpu_t* cpu = list_get(lista_cpus, cpu_elegida);
            socket_interrupt_cpu = cpu->sock_interr;
            enviar_interrupcion_a_cpu(socket_interrupt_cpu);
            pthread_mutex_unlock(&mutex_lista_cpus);
            
        }
    }
    
}



void enviar_interrupcion_a_cpu(int socket_interrupt) {
    // Enviar una señal de interrupción al CPU por el socket correspondiente
    // Por protocolo, se suele enviar el PID del proceso a interrumpir.
    // Aquí se asume que el socket ya está conectado y listo para enviar.

    // Busca el proceso en ejecución en esa CPU
    int pid_a_interrumpir = -1;
    for(int i=0; i < list_size(lista_cpus); i++) {
        cpu_t* cpu = list_get(lista_cpus, i);
        if(cpu->sock_interr == socket_interrupt){
            pthread_mutex_lock(&mutex_exec[i]);
            if (procesos_en_ejecucion[i] != NULL) {
                pid_a_interrumpir = procesos_en_ejecucion[i]->pid;
            }
            pthread_mutex_unlock(&mutex_exec[i]);
            break;
        }
    }
    
    if (pid_a_interrumpir == -1) {
        log_warning(kernel_log, "No se encontró proceso en ejecución para interrumpir en el socket %d", socket_interrupt);
        return;
    }

    // Enviar el PID al CPU por el socket de interrupción
    if (send(socket_interrupt, &pid_a_interrumpir, sizeof(int), 0) <= 0) {
        log_error(kernel_log, "Error al enviar interrupción a CPU (socket %d, PID %d)", socket_interrupt, pid_a_interrumpir);
    } else {
        log_info(kernel_log, "Interrupción enviada a CPU (socket %d) para PID %d", socket_interrupt, pid_a_interrumpir);
    }

    //recibir_interrupcion_y_actualizar_pcb(socket_interrupt);
}
//


void recibir_interrupcion_y_actualizar_pcb(int socket) {
    t_paquete* paquete = recibir_paquete_generico(socket);
    if(!(paquete->codigo_operacion == INTERRUPCION)) {
        
        return;
    }
    int offset = 0, pid, pc;
    memcpy(&pid, paquete->buffer->stream + offset, sizeof(int));
    offset += sizeof(int);
    memcpy(&pc, paquete->buffer->stream + offset, sizeof(int));
    eliminar_paquete(paquete);

    pcb_t* pcb = buscar_pcb_por_pid(pid);
    if(!pcb) {
        log_warning(kernel_log, "No se encontró el proceso con PID %d", pid);
        return;
    }
    if (pcb != NULL) {
        pthread_mutex_lock(&pcb->mutex);
        pcb->pc = pc;
        pthread_mutex_unlock(&pcb->mutex);

        cambiar_estado(pcb, READY);
        // Agregar a cola ready, etc
    }
}

bool cpu_tiene_socket(void* elem) {
    cpu_t* cpu = (cpu_t*) elem;
    int socket_buscado;
    return cpu->sock_interr == socket_buscado;
}

