//#include "../utils/src/utils/protocolo.h"
// #include "../../include/estructuras.h"
/* #include <utils/hello.h> */
/* #include "../../kernel/src/include/estructuras.h" */

#ifndef PROTOCOLO_H
#define PROTOCOLO_H

#include "hello.h"
#include "manejo_pcb.h"


#define MAX_ARGS 3
#define MAX_ARG_LENGTH 64
typedef struct {
    int size;
    void* stream;
} t_buffer;

typedef enum {
    NOOP,
    WRITE,
    READ,
    GOTO,
    IO_SYS,
    INIT_PROC_SYS,
    SUSPEND_PROC,
    DUMP_MEMORY_SYS,
    EXIT_SYS,
    INVALID_INSTRUCTION,
    FIN_IO,
    FIN_PROC_SYS,
    PCB_A_CPU,
    IO_NOMBRE,
    SET_INSTRUCTIONS,
    OP_INIT_PROCESO, //TODO VALIDAR/REEPLAZAR
    OP_PEDIR_INSTRUCCION, //TODO IDEM
    PAGINA_CACHE_ACTUALIZADA,
    SOLICITUD_MARCO_MEMORIA,
    INTERRUPCION,
    DESUSPEND_PROC,
    CPU,
    KERNEL
} op_code;
typedef struct {
    op_code codigo_operacion;
    t_buffer* buffer;
} t_paquete;

typedef struct {
    pcb_t* pcb;
    char dispositivo[16];
    int duracion;
} t_io_request;

// Estructura para pid pc
typedef struct{
  int pid;
  int pc;
} pc_pid_proceso_t;



typedef struct instruccion{
  op_code tipo_instruccion; // Tipo de instruccion (NOOP, WRITE, READ...)
  int cantidad_argumentos; // Cantidad de argumentos que tiene la instruccion
  char argumentos[MAX_ARGS][MAX_ARG_LENGTH]; // Array con los argumentos
} instruccion_t;


/* void mandar_prceso_a_cpu (pcb_t* proceso, int modulo); */



t_paquete* crear_paquete(op_code codigo_operacion);
void agregar_a_paquete(t_paquete* paquete, void* valor, int size); 
void enviar_paquete(t_paquete* paquete, int socket_cliente);
void eliminar_paquete(t_paquete* paquete);
t_paquete* recibir_paquete_generico(int socket_cliente);
pc_pid_proceso_t* desempaquetar_pc_pid(t_paquete* paquete);



/////////////////////////
t_paquete* recibir_paquete(int socket);
///
#endif