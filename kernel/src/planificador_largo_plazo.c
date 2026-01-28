#include "./include/estructuras.h"
#include <unistd.h>
#include <utils/protocolo.h>
extern char* ALGORITMO_CORTO_PLAZO;
extern char* ALGORITMO_INGRESO_A_READY;
extern char* IP_MEMORIA;
extern int PUERTO_MEMORIA;
extern int TIEMPO_SUSPENSION;

extern sem_t sem_largo_plazo;
extern sem_t sem_corto_plazo;
extern pthread_mutex_t mutex_cola_new;
extern pthread_mutex_t mutex_cola_ready;
extern pthread_mutex_t mutex_cola_exec;
extern pthread_mutex_t mutex_cola_blocked;
extern pthread_mutex_t mutex_cola_exit;
extern pthread_mutex_t mutex_cola_io;
extern pthread_mutex_t mutex_cola_susp_ready;
extern pthread_mutex_t mutex_creacion_de_p;
extern pthread_mutex_t mutex_fin_conexiones_cpu;
extern pthread_mutex_t mutex_cola_susp_blocked;
extern pthread_mutex_t mutex_creacion_hilo;
extern pthread_mutex_t toqueteando_pcbs;


extern pthread_t conexions_cpus;
extern t_list* cola_susp_ready;
extern t_log* kernel_log;
extern t_list* lista_cpus;
pcb_t** procesos_en_ejecucion = NULL;

void esperar_inicio_planificacion() {
    log_info(kernel_log,"Planificador en STOP. Presione Enter para iniciar...\n");
    getchar();


    pthread_cancel(conexions_cpus);
    pthread_join(conexions_cpus, NULL);


    pthread_mutex_lock(&mutex_lista_cpus);
    int cantidad_cpus = list_size(lista_cpus);
    pthread_mutex_unlock(&mutex_lista_cpus);

    procesos_en_ejecucion = malloc(sizeof(pcb_t*) * cantidad_cpus);
    for(int i = 0; i < cantidad_cpus; i++) {
    procesos_en_ejecucion[i] = NULL;
}

    for(int i =0; i < cantidad_cpus; i++){
        pthread_mutex_init(&mutex_exec[i], NULL);
        pthread_t hilo_planificador_corto;
        id_y_socket* cpu_data=malloc(sizeof(id_y_socket));
        pthread_mutex_lock(&mutex_lista_cpus);
        cpu_t* cpu= list_get(lista_cpus,i);
        pthread_mutex_unlock(&mutex_lista_cpus);
        cpu_data->soket_dispch = cpu->sock_disp;
        cpu_data->id_cpu = cpu->id;
        
        pthread_mutex_lock(&mutex_creacion_hilo);
        pthread_create(&hilo_planificador_corto, NULL, planificador_corto_plazo,cpu_data);
        pthread_detach(hilo_planificador_corto);
        pthread_mutex_unlock(&mutex_creacion_hilo);

        procesos_en_ejecucion[i] = NULL;
        
    }

    printf("Planificador de Largo Plazo iniciado.\n");

}

bool solicitar_inicio_proceso_memoria(char * nombre, int pid, int tamanio) {
    int socket_memoria = crear_conexion(kernel_log, IP_MEMORIA, PUERTO_MEMORIA);
    op_code codigo=KERNEL;
    send(socket_memoria,&codigo,sizeof(op_code),0);

    int tamanio_nombre = strlen(nombre)+1;
    t_paquete* paquete = crear_paquete(INIT_PROC_SYS);
    agregar_a_paquete(paquete, &pid, sizeof(int));
    agregar_a_paquete(paquete, &tamanio, sizeof(int));
    agregar_a_paquete(paquete,&tamanio_nombre, sizeof(int));
    agregar_a_paquete(paquete,nombre, tamanio_nombre);
    enviar_paquete(paquete,socket_memoria);
    

    int respuesta = 1;
    recv(socket_memoria, &respuesta, sizeof(int), MSG_WAITALL);
    eliminar_paquete(paquete);
    close(socket_memoria);

    return respuesta == 0;
}
bool solicitar_desuspencion_proceso_memoria( int pid) {
    int socket_memoria = crear_conexion(kernel_log, IP_MEMORIA, PUERTO_MEMORIA);
    op_code codigo=KERNEL;
    send(socket_memoria,&codigo,sizeof(op_code),0);

    t_paquete* paquete = crear_paquete(DESUSPEND_PROC);
    agregar_a_paquete(paquete, &pid, sizeof(int));
    enviar_paquete(paquete,socket_memoria);
    

    int respuesta = 0;
    recv(socket_memoria, &respuesta, sizeof(int), MSG_WAITALL);

    eliminar_paquete(paquete);
    close(socket_memoria);

    return respuesta == 0; 
}
bool solicitar_suspencion_proceso_memoria(int pid) {
    int socket_memoria = crear_conexion(kernel_log, IP_MEMORIA, PUERTO_MEMORIA);
    op_code codigo=KERNEL;
    send(socket_memoria,&codigo,sizeof(op_code),0);
    t_paquete* paquete = crear_paquete(SUSPEND_PROC);
    agregar_a_paquete(paquete, &pid, sizeof(int));
    enviar_paquete(paquete, socket_memoria);

    int respuesta = 0;
    recv(socket_memoria, &respuesta, sizeof(int), MSG_WAITALL);

    eliminar_paquete(paquete);
    close(socket_memoria);

    return respuesta == 0;
}

bool menor_tamanio(void* a, void* b) {
    pcb_t* pcb_a = (pcb_t*)a;
    pcb_t* pcb_b = (pcb_t*)b;
    return pcb_a->tamanio < pcb_b->tamanio;
}


void* planificador_largo_plazo(void* _) {
    esperar_inicio_planificacion();
    while (1) {

        sem_wait(&sem_largo_plazo);

        // SUSP READY
        pthread_mutex_lock(&mutex_cola_susp_ready);
        

        while (!list_is_empty(cola_susp_ready)) {
            pcb_t* pcb = list_get(cola_susp_ready, 0);
            if (solicitar_desuspencion_proceso_memoria(pcb->pid)) {

                list_remove(cola_susp_ready, 0);
                
                cambiar_estado(pcb, READY);

            } else {
                break;
            }
           
        }
        pthread_mutex_unlock(&mutex_cola_susp_ready);

        // NEW
        pthread_mutex_lock(&mutex_cola_new);
        //log_info(kernel_log, "antes de algoritmo a FIFO");
        if (strcmp(ALGORITMO_INGRESO_A_READY,"FIFO")==0) {
            while (!list_is_empty(cola_new)) {
                pcb_t* pcb = list_get(cola_new, 0);
                if (solicitar_inicio_proceso_memoria(pcb->nombre_archivo,pcb->pid, pcb->tamanio)) {
                    list_remove(cola_new, 0);
                    cambiar_estado(pcb, READY);
                    
                } else {
                    
                    log_info(kernel_log, "Memoria rechazó el proceso %d, se intenta con el siguiente", pcb->pid);
                    
                    break;
                }
            }
        } else if (strcmp(ALGORITMO_INGRESO_A_READY,"PMCP")==0) {
            list_sort(cola_new, menor_tamanio);
            int tam = list_size(cola_new);
            if(tam == 0){
                pthread_mutex_unlock(&mutex_cola_new);
                continue;
            }
            //log_info(kernel_log, "pase el list sort");
            //int i = 0;
            while (!list_is_empty(cola_new)) {
                pcb_t* pcb = list_get(cola_new,0);
                if (solicitar_inicio_proceso_memoria(pcb->nombre_archivo,pcb->pid, pcb->tamanio)) {

                    list_remove(cola_new, 0);
                    cambiar_estado(pcb, READY);

                } else {
                    //log_info(kernel_log,"itero %d",i);
                    // Si la memoria rechaza el proceso, avanza al siguiente
                    break;
                    //i++;
                }
            }
        }
        pthread_mutex_unlock(&mutex_cola_new);

    }
    return NULL;
}

int buscar_indice(pcb_t* pcb_buscado, t_list* lista){
    
    for(int i=0;i<list_size(lista);i++){
        pcb_t* pcb =list_get(lista,i);
        if(pcb_buscado->pid == pcb->pid) {
            return i;
        }
    }
    return -1;
}


// void* mediano_plazo(pcb_t* pcb){
//     if (pcb != NULL) {

//         int indice = -1;
//         pthread_mutex_lock(&mutex_cola_blocked);

//         indice = buscar_indice(pcb, cola_blocked);
//         if (indice != -1) {
//             pthread_mutex_lock(&pcb->mutex);
//             // Es seguro remover el PCB
//             list_remove(cola_blocked, indice);
//             pthread_mutex_unlock(&pcb->mutex);
//         }
        
//         pthread_mutex_unlock(&mutex_cola_blocked);

//         int estado_anterior;
//         int veces_estado_blocked_anterior;
//         int pid_proceso;

//         // Primer lock/unlock: solo para lectura
//         pthread_mutex_lock(&pcb->mutex);
//         estado_anterior = pcb->estado;
//         veces_estado_blocked_anterior = pcb->me[2];
//         pthread_mutex_unlock(&pcb->mutex);

//         usleep(TIEMPO_SUSPENSION * 1000);

//         int estado_actual;
//         int veces_estado_blocked_posterior;
//         //pthread_mutex_lock(&toqueteando_pcbs);
//         if(pcb!=NULL){ 
//             // Segundo lock/unlock: solo para lectura
//             pthread_mutex_lock(&pcb->mutex);
//             estado_actual = pcb->estado;
//             veces_estado_blocked_posterior = pcb->me[2];
//             pid_proceso = pcb->pid;
//             pthread_mutex_unlock(&pcb->mutex);

//             log_info(kernel_log, "pid es %d del que se va a bloquear", pid_proceso);

//             // Tercer lock: solo si vamos a modificar
//             int suspender = 0;


//             if (estado_actual == BLOCKED && estado_anterior == estado_actual &&
//                 veces_estado_blocked_anterior == veces_estado_blocked_posterior) {

//                 // Solo suspendo si la función de memoria lo permite
//                 if (solicitar_suspencion_proceso_memoria(pid_proceso)) {
//                     suspender = 1; // Flag para saber que hay que cambiar estado
//                 }
//             }

//             if (suspender) {
//                 pthread_mutex_lock(&mutex_cola_blocked);
//                 int indice = buscar_indice(pcb, cola_blocked);
//                 pcb = list_remove(cola_blocked, indice);
//                 pthread_mutex_unlock(&mutex_cola_blocked);

//                 cambiar_estado(pcb, SUSP_BLOKED);
//                 sem_post(&sem_largo_plazo);
//             } else {
//                 // No es necesario unlock aquí, ya lo hicimos arriba
//                 log_info(kernel_log, "No se pudo suspender el proceso o el proceso ya no está bloqueado.");
//                 }
//             }
//         //pthread_mutex_unlock(&toqueteando_pcbs);
//         }

//     return NULL;
//         }
 
 
void* mediano_plazo(pcb_t* pcb){
    if (pcb != NULL) {
        int estado_anterior;
        int veces_estado_blocked_anterior;

        // Primer lock: solo para lectura
        pthread_mutex_lock(&pcb->mutex);
        estado_anterior = pcb->estado;
        veces_estado_blocked_anterior = pcb->me[BLOCKED];
        pthread_mutex_unlock(&pcb->mutex);

        usleep(TIEMPO_SUSPENSION * 1000);

        int estado_actual;
        int veces_estado_blocked_posterior;
        int pid_proceso;

        // Segundo lock: solo para lectura
        pthread_mutex_lock(&pcb->mutex);
        estado_actual = pcb->estado;
        veces_estado_blocked_posterior = pcb->me[BLOCKED];
        pid_proceso = pcb->pid;
        pthread_mutex_unlock(&pcb->mutex);


        // Tercer lock: solo si vamos a modificar
        int suspender = 0;

        if (estado_actual == BLOCKED && estado_anterior == estado_actual &&
            veces_estado_blocked_anterior == veces_estado_blocked_posterior) {

            // Solo suspendo si la función de memoria lo permite
            if (solicitar_suspencion_proceso_memoria(pid_proceso)) {
                suspender = 1; // Flag para saber que hay que cambiar estado
            }
        }

        if (suspender) {
            pthread_mutex_lock(&mutex_cola_blocked);
            int indice = buscar_indice(pcb, cola_blocked);
            if (indice != -1) {
                pthread_mutex_lock(&pcb->mutex);
                list_remove(cola_blocked, indice);
                pthread_mutex_unlock(&pcb->mutex);

                cambiar_estado(pcb, SUSP_BLOKED);
                sem_post(&sem_largo_plazo);
            }
            pthread_mutex_unlock(&mutex_cola_blocked);
        } else {
            // No es necesario unlock aquí, ya lo hicimos arriba
            log_info(kernel_log, "No se pudo suspender el proceso o el proceso ya no está bloqueado.");
        }
    }

    return NULL;
}
