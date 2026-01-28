#ifndef ESTRUCTURAS_HILOS
#define ESTRUCTURAS_HILOS
#include <pthread.h>
#include <semaphore.h>
#include <commons/collections/list.h>
#include <commons/log.h>
#include <commons/collections/queue.h>
#include <stdbool.h>
#include <../../utils/src/utils/protocolo.h>
#include <../../utils/src/utils/manejo_pcb.h>






//STRUCTURAS
//---------------------------------------------------------------



/* typedef struct {
    pcb_t* pcb;
    char dispositivo[16];
    int duracion;
} t_io_request; */

typedef struct {
    char* nombre;
    int socket_io;
    t_list* cola_bloqueados;
    bool ocupado;
} dispositivo_io_t;

typedef struct{
	t_log* logger;
	int puerto;
} argumentos_conexiones;
typedef struct{
	char* ip;
	t_log* logger;
	int puerto;
} argumentos_memoria;

typedef enum {
    RESPUESTA_EXIT,
    RESPUESTA_IO
} tipo_respuesta_cpu;

typedef struct {
    int pid;
    tipo_respuesta_cpu tipo;
    char dispositivo[32];  // solo si es IO
    int duracion;          // en milisegundos, solo si es IO
} t_respuesta_cpu;

typedef struct {
    int pid;
    int pc;
    op_code tipo;

    // Parámetros opcionales según la syscall
    char* nombre_archivo;     // INIT_PROC
    int tamanio;              // INIT_PROC

    char* dispositivo;        // IO
    int duracion;             // IO
} t_syscall; 

typedef struct 
{
    int id_cpu;
    int soket_dispch;
}id_y_socket;

typedef struct{
    int id;
    int sock_interr;
    int sock_disp;
    bool ocupado;
}cpu_t;

typedef struct{
    int socket_dispatch;
    int socket_interrupt;
} sockets_tno ;

extern t_list* cola_new;
extern t_list* cola_ready;
extern t_list* cola_exec;
extern t_list* cola_susp_ready;
extern t_list* cola_susp_blocked;
extern t_list* cola_blocked;
extern t_list* cola_exit;
extern t_list* dispositivos_io;
extern t_list* cola_bloquedos;
extern t_list* lista_cpus;
extern t_list* lista_io_en_espera;


//-----------------------------------------------------------------

//SEMAFOROS
//-------------------------------------------------------------------------
extern pthread_mutex_t mutex_cola_new;
extern pthread_mutex_t mutex_cola_ready;
extern pthread_mutex_t mutex_cola_exec;
extern pthread_mutex_t mutex_cola_blocked;
extern pthread_mutex_t mutex_cola_susp_blocked;
extern pthread_mutex_t mutex_cola_susp_ready;
extern pthread_mutex_t mutex_cola_exit;
extern pthread_mutex_t mutex_dispositivos_io;
extern pthread_mutex_t mutex_cola_bloqueados;
extern pthread_mutex_t mutex_exec[5];
extern pthread_mutex_t mutex_lista_cpus;
extern pthread_mutex_t mutex_conexions_cpus;

extern sem_t sem_largo_plazo;
extern sem_t sem_corto_plazo;


extern t_log* kernel_log;


//
void* planificador_corto_plazo(void* args);
void* planificador_largo_plazo(void* _);
void* mediano_plazo(pcb_t* pcb);
void inicializar_dispositivo_io(char* nombre, int socket_io);
void syscall_dump_memory(int pid,int pc);
dispositivo_io_t* buscar_dispositivo_por_socket(int socket_io);
void* recibir_fin_io(int socket_io);
bool io_libre(char* dispositivo);
bool io_existe(char* dispositivo);
void io_enviar_peticion(char* nombre);
void io_encolar_proceso(char* nombre, pcb_t* pcb, int duracion);
pcb_t* buscar_pcb_por_pid(int pid);
t_syscall* recibir_syscall(int socket_cpu);
void remover_pcb_de_colas(pcb_t* pcb);
void finalizar_proceso_por_io(int pid);
void manejar_solicitud_io(int pid,int pc, char* dispositivo, int duracion, int socket_io);
bool finalizar_proceso(int pid);
pcb_t* crear_pcb(int tamanio,char* nombre);
void destruir_syscall(t_syscall* syscall);
void remover_pcb_de_colas(pcb_t* pcb);
pcb_t* buscar_en_lista(t_list* lista, pthread_mutex_t* mutex, int pid);
char* estado_proceso_a_string(estado_proceso proceso);
void evaluar_posible_desalojo(pcb_t* pcb);
void enviar_pcb_a_cpu(pcb_t* pcb, int socket_cpu);
void enviar_interrupcion_a_cpu(int socket_interrupt);
t_log* inicializar_kernel_log(void);
t_config* inicializar_kernel_config(char* path);
bool solicitar_inicio_proceso_memoria(char* nombre_proceso, int pid, int tamanio);
bool solicitar_supencion_proceso_memoria(int pid);
void recibir_interrupcion_y_actualizar_pcb(int socket);
dispositivo_io_t* buscar_dispositivo_io_por_nombre(t_list* dispositivos_io, char* nombre_buscado);
int obtener_id_cpu_libre(void);
void* atender_syscall(t_syscall* syscall);
void* loguear_metricas_estado(pcb_t*);
bool cpu_tiene_socket(void* );
void* manejo_io(int socket_io);
int buscar_indice(pcb_t* pcb_buscado, t_list* lista);
char* opCodeAString(op_code op);
void destruir_io_request(t_io_request* req);
void remover_requests_io_de_pcb(pcb_t* pcb);
void destruir_pcb(pcb_t* proceso);
void destruir_dispositivo_io(dispositivo_io_t* disp);
//----------------------------------------------------------------------------

#endif