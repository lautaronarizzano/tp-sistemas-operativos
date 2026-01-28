#include "kernel.h"
#include "../src/include/estructuras.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <commons/config.h>
#include <commons/log.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <netinet/in.h>
#include <unistd.h>
#include <netdb.h>
extern sem_t sem_largo_plazo;
extern sem_t sem_corto_plazo;
extern sem_t nuevo_io;
extern int cant_io;
extern pthread_mutex_t mutex_exec[5]; 
pthread_t conexions_cpus;
extern t_list* lista_cpus;
extern pcb_t** procesos_en_ejecucion;
// int conectar(char* ip, int puerto);
void* conectarconmemoria(void* args);
void* crear_hilo_modulo_io(void* arg);
extern pthread_mutex_t mutex_pid_actual;
void* crear_conexiones_cpu(void*);
extern pthread_mutex_t toqueteando_pcbs;
extern pthread_mutex_t mutex_creacion_hilo;


int main(int argc, char* argv[]) {
    if(argc != 4){
        printf("Uso: %s <archivo_pseudocodigo> <tamanio_proceso>\n", argv[0]);
        return EXIT_FAILURE;
    }

    char* nombre_proceso = argv[1];
    int tamanio_proceso = atoi(argv[2]);
    char* path_config=  argv[3];

    
    printf("Path pseudocodigo: %s\n", nombre_proceso);
    printf("Tamaño proceso: %d\n", tamanio_proceso);

    // inicializacion de Log y Config    
    t_log* kernel_log = inicializar_kernel_log();
    t_config* kernel_config = inicializar_kernel_config(path_config);     
    
    //inicializar listas
    cola_new = list_create();
    cola_ready = list_create();
    cola_exec = list_create();
    cola_blocked = list_create();
    cola_exit = list_create();
    cola_susp_blocked = list_create();
    //cola_io = list_create(); 
    cola_susp_ready = list_create();
    dispositivos_io = list_create();
    lista_cpus = list_create();
    lista_io_en_espera =list_create();


    
    //inicializar mutex

    pthread_mutex_init(&mutex_cola_new, NULL);
    pthread_mutex_init(&mutex_cola_ready, NULL);
    pthread_mutex_init(&mutex_cola_exec, NULL);
    pthread_mutex_init(&mutex_cola_blocked, NULL);
    pthread_mutex_init(&mutex_cola_exit, NULL);
    pthread_mutex_init(&mutex_dispositivos_io, NULL);
    //pthread_mutex_init(&mutex_tipos_io, NULL);
    pthread_mutex_init(&mutex_cola_susp_blocked, NULL);
    pthread_mutex_init(&mutex_cola_susp_ready, NULL);
    pthread_mutex_init(&mutex_cola_bloqueados, NULL);
    pthread_mutex_init(&mutex_lista_cpus, NULL);
    pthread_mutex_init(&mutex_pid_actual, NULL);
    pthread_mutex_init(&toqueteando_pcbs,NULL);
    pthread_mutex_init(&mutex_creacion_hilo,NULL);

    // Inicializar sistema IO V2
    //inicializar_io_v2();
    

    //inicializar semaforos
    sem_init(&sem_corto_plazo, 0, 0);
    sem_init(&sem_largo_plazo, 0,0);
    sem_init(&nuevo_io,0,0);


    //crear hilos de planificacion
    

    printf("Kernel iniciado y listo para recibir procesos.\n");

    //crear proceso
    // for(int i=0;i<5;i++) {
    //     pcb_t* proceso = crear_proceso();
    //     mover_a_ready(proceso);
    // }
    
    //LAS CONEXIONES A MEMORIA SON EFIMERAS. AKA: SE CREAN SOLO POR DEMANDA
    //ESTO NO SE NECESITA
    /* pthread_t hilo_memoria;
    pthread_create(&hilo_memoria,NULL, conectarconmemoria, argumentos_memoria); */
    crear_pcb(tamanio_proceso,nombre_proceso);
    
    /*pthread_t hilo_planificador_corto;
    pthread_create(&hilo_planificador_corto, NULL, planificador_corto_plazo, NULL);*/

    pthread_mutex_lock(&mutex_creacion_hilo);
    pthread_t hilo_planificador_largo;
    pthread_create(&hilo_planificador_largo, NULL, planificador_largo_plazo, NULL);
    pthread_detach(&hilo_planificador_largo);
    pthread_mutex_unlock(&mutex_creacion_hilo);

    argumentos_conexion* memoria = cargar_argumentos(IP_MEMORIA,kernel_log,PUERTO_MEMORIA, "", "CONEXION_MEMORIA");

    printf("Conectando a memoria en %s:%d\n", memoria->ip, memoria->puerto);
    
    /*pthread_t hilo_dispatch;
    argumentos_conexion* dispatch = cargar_argumentos("",kernel_log,PUERTO_ESCUCHA_DISPATCH,"","conexion_dispatch_cpu");
    pthread_create(&hilo_dispatch,NULL, crear_hilo_modulo,dispatch);

    pthread_t hilo_interrupt;
    argumentos_conexion* interrupt = cargar_argumentos("",kernel_log,PUERTO_ESCUCHA_INTERRUPT,"","conexion_interrupt_cpu");
    pthread_create(&hilo_interrupt,NULL, crear_hilo_modulo,interrupt);*/


    pthread_mutex_lock(&mutex_creacion_hilo);
    pthread_create(&conexions_cpus,NULL, crear_conexiones_cpu,NULL);
    pthread_detach(&conexions_cpus);
    pthread_mutex_unlock(&mutex_creacion_hilo);

    
    pthread_t hilo_IO;
    argumentos_conexion* IO = cargar_argumentos("",kernel_log,PUERTO_ESCUCHA_IO,"","conexion con ios");
    pthread_mutex_lock(&mutex_creacion_hilo);
    pthread_create(&hilo_IO, NULL, crear_hilo_modulo_io,IO);
    pthread_detach(&hilo_IO);
    pthread_mutex_unlock(&mutex_creacion_hilo);
    //printf("Hilos de conexión creados y esperando conexiones...\n");
    /* pthread_join(hilo_memoria,NULL); */
    /*pthread_join(hilo_interrupt,NULL);
    
    pthread_join(hilo_dispatch,NULL);*/
    pthread_join(hilo_IO,NULL);
    free(procesos_en_ejecucion);
    
    config_destroy(kernel_config);
    log_destroy(kernel_log);
    
    return 0;
} 


void* crear_hilo_modulo_io(void* arg){
    argumentos_conexiones* args = (argumentos_conexiones*) arg;
    int puerto_io = args->puerto;
    //free(args->logger);
    free(args);
    int socket_modulo = iniciar_servidor(kernel_log, puerto_io);
    while(1){
        
        
        int cocket_psota = esperar_cliente(kernel_log,socket_modulo);
        if (socket_modulo == -1) {
            log_error(kernel_log, "Fallo la conexión con el modulo.");
            return NULL;
        }
        //if (socket_modulo == 0 )sleep(100);
        /*int socket_dispatch_server = iniciar_servidor(args->logger, args->puerto);
        int socket_dispatch_cliente = esperar_cliente(args->logger, socket_dispatch_server);*/
    t_paquete* paquete = recibir_paquete_generico(cocket_psota);
    
    
    // === NUEVA LÓGICA IO V2 ===
    int offset = 0;
    uint32_t size_nombre=0;
    //error aca
    
    memcpy(&size_nombre, paquete->buffer->stream + offset, sizeof(uint32_t));
    offset += sizeof(uint32_t);
    dispositivo_io_t* dispositivo_io = malloc(sizeof(dispositivo_io_t));
    dispositivo_io->nombre = malloc(size_nombre);
    memcpy(dispositivo_io->nombre, paquete->buffer->stream + offset, size_nombre);
    offset += size_nombre;
    dispositivo_io->nombre[size_nombre - 1] = '\0';
    eliminar_paquete(paquete);
        
    //log_info(kernel_log,"se cargo %d discpositivo %s y  %d",size_nombre,dispositivo_io->nombre,dispositivo_io->socket_io);
        
        dispositivo_io->cola_bloqueados = list_create();
        dispositivo_io->ocupado = false;
        dispositivo_io->socket_io=cocket_psota;
        
    //zona critica
        pthread_mutex_lock(&mutex_dispositivos_io);
        list_add(dispositivos_io , dispositivo_io);
        cant_io++;
        pthread_mutex_unlock(&mutex_dispositivos_io);
    //
    pthread_t hilo_io;
    pthread_mutex_lock(&mutex_creacion_hilo);
    pthread_create(&hilo_io, NULL, manejo_io,dispositivo_io->socket_io);
    pthread_detach(&hilo_io);
    pthread_mutex_unlock(&mutex_creacion_hilo);

    
    }
    //poner swich
}

void* conectarconmemoria(void* arg){ 
    argumentos_memoria* args = (argumentos_memoria*) arg;
    int socket_memoria = crear_conexion(kernel_log,args->ip, args->puerto);
    if (socket_memoria == -1) {
        log_error(args->logger, "Fallo la conexión con la memoria.");
        return (void*)EXIT_FAILURE;
    }

    log_info(args->logger, "Conectado al memoria en %s:%d", "ip_memoria", args->puerto);
    log_info(args->logger, "Memoria conectada. Esperando peticiones...");
    char* handshake = "KERNEL";
    uint32_t size = strlen(handshake) + 1;
    send(socket_memoria, &size, sizeof(uint32_t), 0);
    send(socket_memoria, handshake, size, 0);
    log_info(args->logger, "Handshake enviado con nombre: %s", "kernel");

    return NULL;
    ///poner swich case
}

void* crear_conexiones_cpu(void*){
int id=1;
    int socket_serv_disp = iniciar_servidor(kernel_log, PUERTO_ESCUCHA_DISPATCH);
    int socket_interrupt_server = iniciar_servidor(kernel_log, PUERTO_ESCUCHA_INTERRUPT);
    while(1){
        int socket_dispatch = esperar_cliente(kernel_log, socket_serv_disp);
        cpu_t* cpu_a_cargar =malloc(sizeof(cpu_t));

        cpu_a_cargar->sock_disp = socket_dispatch;
        if (cpu_a_cargar->sock_disp == -1) {
            log_error(kernel_log, "Fallo la conexión con el modulo.");
            return NULL;
        }
        cpu_a_cargar->sock_interr = esperar_cliente(kernel_log,socket_interrupt_server);
        if (cpu_a_cargar->sock_interr == -1) {
            log_error(kernel_log, "Fallo la conexión con el modulo.");
            return NULL;
        }
        cpu_a_cargar->id = id;
        cpu_a_cargar->ocupado = false;

        pthread_mutex_lock(&mutex_lista_cpus);
        list_add(lista_cpus,cpu_a_cargar );
        pthread_mutex_unlock(&mutex_lista_cpus);
        id++;        
    }
}

// SOCKET CONEXION MEMORIA
    ////int socket_memoria_cliente = crear_conexion(kernel_log, IP_MEMORIA, PUERTO_MEMORIA);
    // HANDSHAKE
    ////char* identificador = "Kernel";
    ////enviar_handshake(kernel_log, socket_memoria_cliente, identificador);

    // SOCKET SERVIDOR PARA CPU/IO
    
    ////int socket_interrupt_server = iniciar_servidor(kernel_log, PUERTO_ESCUCHA_INTERRUPT);
    ////int socket_io_server = iniciar_servidor(kernel_log, PUERTO_ESCUCHA_IO);

    // ESPERAR A QUE SE CONECTEN
    ////int socket_dispatch_cliente = esperar_cliente(kernel_log, socket_dispatch_server);
    ////int socket_interrupt_cliente = esperar_cliente(kernel_log, socket_interrupt_server);
    ////int socket_io_cliente = esperar_cliente(kernel_log, socket_io_server);


    // printf("hola %s",puerto_dispatch);    
    //log_info(logger, "lei %d", puerto_dispatch);
    //------------------------------
    //int socket_servidor = iniciar_servidor(logger, ip_memoria, puerto_memoria);
    ///esperar_cliente(logger,"memoria",soket_servidor);
    //crear_conexion(logger, ip_memoria, puerto_memoria);
    //------------------------------
    //int sokert_dispatch_cpu=  iniciar_servidor(logger, ip_CPU, puerto_dispatch);
    //int socket_dispatch = esperar_cliente(logger, "Cpu", socket_dispatch_cpu);
    //crear_conexion(logger,ip_CPU,puerto_dispatch);
    // recibir_mensaje(logger, socket_dispatch);
    // recibir_mensaje(logger, socket_dispatch);

    // log_info(logger, "Kernel esta activo %d");
    // log_info(logger, puerto_io);
   // pthread_t hilo_memoria;
    
    //------------------------------------------------------------------------------------------
    /* MODULO MEMORIA */
    /*pthread_create(&hilo_memoria,NULL,conectarconmemoria,data);
    pthread_join(hilo_memoria,NULL);
    free(data);*/

    
    //int servidor_dispatch = iniciar_servidor(puerto_dispatch, logger);
    //int servidor_interrupt = iniciar_servidor(puerto_interrupt, logger);
    
    /*if (servidor_dispatch == -1) {
        log_error(logger, "No se pudo iniciar servidor");
        return EXIT_FAILURE;
    }*/

    //aceptar_conexion(servidor_dispatch, logger, "DISPATCH");
    //aceptar_conexion(servidor_interrupt, logger, "INTERRUPT");
    //esperar_conexion(puerto_io,"IO", logger);
        


// int conectar(char* ip, int puerto) {

//     int socket_io = socket(AF_INET, SOCK_STREAM, 0);
//     if (socket_io == -1)
//       return -1;


//     struct sockaddr_in direccion;
//     direccion.sin_family = AF_INET;
//     direccion.sin_port = htons(puerto);
//     direccion.sin_addr.s_addr = inet_addr(ip);

//     if (connect(socket_io, (void *)&direccion, sizeof(direccion)) != 0)
//     {
//         close(socket_io);
//         return -1;
//     }

//     return socket_io;
// };
/* argumentos_conexiones* cargar_argumentos(char* ip,t_log* logger, int  puerto){
    argumentos_conexiones* data = malloc(sizeof(argumentos_conexiones));
    data->logger = logger;
    data->puerto = puerto;
    return data;
}

argumentos_memoria* cargar_memoria(char* ip,t_log* logger, int  puerto){
    argumentos_conexiones* data = malloc(sizeof(argumentos_memoria));
    data->ip= ip;
    data->logger = logger;
    data->puerto = puerto;
    return data;
} */
