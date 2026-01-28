#include "./include/estructuras.h"
#include <unistd.h>
extern char* ALGORITMO_CORTO_PLAZO;
extern double ALFA;
extern t_list* lista_cpus;
extern pcb_t** procesos_en_ejecucion;
extern pthread_mutex_t mutex_creacion_hilo;

void* planificador_corto_plazo(void* args) {
    
    id_y_socket* cpu_ident = (id_y_socket*)args;
    
    int64_t rafaga_real;

    while (1) {
        sem_wait(&sem_corto_plazo);
        //log_info(kernel_log, "pase corto");
        pthread_mutex_lock(&mutex_cola_ready);
        pcb_t* pcb = NULL;

        if (strcmp(ALGORITMO_CORTO_PLAZO, "FIFO") == 0) {
            if (!list_is_empty(cola_ready))
                pcb = list_remove(cola_ready, 0);
        }
        //SJF y SRT: seleccioná el de menor estimación
        else if (strcmp(ALGORITMO_CORTO_PLAZO, "SJF") == 0 || strcmp(ALGORITMO_CORTO_PLAZO, "SRT") == 0) {
            int min_idx = -1;
            double min_estim = 1e9;
            for (int i = 0; i < list_size(cola_ready); i++) {
                pcb_t* candidato = list_get(cola_ready, i);
                pthread_mutex_lock(&candidato->mutex);
                if (candidato->estimacion < min_estim) {
                    min_estim = candidato->estimacion;
                    min_idx = i;
                }
                pthread_mutex_unlock(&candidato->mutex);
            }
            //log_info(kernel_log, "MIN INDEX %d",min_idx);
            if (min_idx != -1){
                pcb = list_remove(cola_ready, min_idx);
            }
        }
        
         pthread_mutex_unlock(&mutex_cola_ready); 
        if (!pcb) continue;

        

        cambiar_estado(pcb, EXEC);

        pthread_mutex_lock(&mutex_exec[cpu_ident->id_cpu-1]);
        procesos_en_ejecucion[cpu_ident->id_cpu-1] = pcb;
        pthread_mutex_unlock(&mutex_exec[cpu_ident->id_cpu-1]);
        
        t_temporal* tiempoEnExecute = temporal_create();
        inict_proc:

        //Enviar PCB a la CPU 
        pthread_mutex_lock(&mutex_lista_cpus);
        //log_warning(kernel_log, "-------------------------------CPU AGARRA %d", list_size(lista_cpus));
        cpu_t* cpu = list_get(lista_cpus,cpu_ident->id_cpu-1);
        pthread_mutex_unlock(&mutex_lista_cpus);

        enviar_pcb_a_cpu(pcb, cpu_ident->soket_dispch); //CAMBIAR A LISTA DE CPUS
        //log_info(kernel_log, "SE ENVIO PCB A CPU con esta estimacion %d",pcb->estimacion);
        
        t_syscall* respuesta = recibir_syscall(cpu_ident->soket_dispch);

        log_info(kernel_log, "## (%d) - Solicitó syscall: %s", respuesta->pid,  opCodeAString(respuesta->tipo));

        //log_info(kernel_log, "RECIBI RESPUESTA DE CPU");
        //log_info(kernel_log, "ESTIMACION DE PCB DESDE CORTO PLAZO %d", pcb->estimacion);
      

        if(respuesta->tipo == EXIT_SYS) {
            pthread_mutex_lock(&mutex_lista_cpus);
            cpu->ocupado = false;
            pthread_mutex_unlock(&mutex_lista_cpus);
            // NO limpiar procesos_en_ejecucion aquí - lo hará atender_syscall()
        }
        
        if(respuesta->tipo != INIT_PROC_SYS) {

        rafaga_real = temporal_gettime(tiempoEnExecute);
        //log_info(kernel_log, "TIEMPO EN EXECUTEEEEE %d", rafaga_real);
        temporal_destroy(tiempoEnExecute);
    
        //Actualizar estimacion
        pthread_mutex_lock(&pcb->mutex);
        
        pcb->estimacion_anterior = pcb->estimacion;
        //log_info(kernel_log, "ESTIMACION ANTES DE SER ACTUALIZADAAAAA ---------------%d", pcb->estimacion);

        pcb->estimacion = ALFA * rafaga_real + (1 - ALFA) * pcb->estimacion_anterior;

        //log_info(kernel_log, "ESTIMACION ACTUALIZADAAAAA ---------------%d", pcb->estimacion);

        pthread_mutex_unlock(&pcb->mutex);
        }
        
        op_code tipo_de_respuesta = respuesta->tipo;
        int pc_respuesta = respuesta->pc;

        if(tipo_de_respuesta == INIT_PROC_SYS) {
            pthread_mutex_lock(&pcb->mutex);
            pcb->pc = pc_respuesta;
            pthread_mutex_unlock(&pcb->mutex);
        }
        pthread_mutex_lock(&mutex_creacion_hilo);
        pthread_t hilo_syscall;
        pthread_create(&hilo_syscall,NULL,atender_syscall, respuesta);
        pthread_detach(hilo_syscall);
        pthread_mutex_unlock(&mutex_creacion_hilo);

        if(tipo_de_respuesta == INIT_PROC_SYS) {
            
            goto inict_proc;
            //cambiar_estado(pcb, READY);
            
            // NO limpiar procesos_en_ejecucion aquí - lo hará atender_syscall()
        }

    }
    return NULL;
}


void enviar_pcb_a_cpu(pcb_t* pcb, int socket) {
    t_paquete* paquete = crear_paquete(PCB_A_CPU);
    agregar_a_paquete(paquete, &(pcb->pid), sizeof(int));
    agregar_a_paquete(paquete, &(pcb->pc), sizeof(int));

    enviar_paquete(paquete, socket);
    eliminar_paquete(paquete);
}


int obtener_id_cpu_libre(void) {
    pthread_mutex_lock(&mutex_lista_cpus);
    int tam = list_size(lista_cpus);
    for (int i = 0; i < tam; i++) {
        cpu_t* cpu = (cpu_t*) list_get(lista_cpus, i);
        if (!cpu->ocupado) {
            cpu->ocupado = true;
            pthread_mutex_unlock(&mutex_lista_cpus);
            return cpu->id-1;
        }
        list_add_in_index(lista_cpus,i,cpu);
    }
    pthread_mutex_unlock(&mutex_lista_cpus);
    return -1; // No hay CPU libre
}

char* opCodeAString(op_code op) {
    switch(op) {
        case INIT_PROC_SYS:      return "INIT_PROC_SYS";
        case EXIT_SYS:           return "EXIT_SYS";
        case IO_SYS:             return "IO_SYS";
        case DUMP_MEMORY_SYS:    return "DUMP_MEMORY_SYS";
        case INTERRUPCION:       return "INTERRUPCION";
        default:                 return "UNKNOWN";
    }
}
