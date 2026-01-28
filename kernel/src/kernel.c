
#include <stdio.h>
#include <stdlib.h>
#include <kernel.h>
#include <commons/config.h>
#include <commons/log.h>
#include <semaphore.h>

char* IP_MEMORIA;
int PUERTO_MEMORIA;
int PUERTO_ESCUCHA_DISPATCH;
int PUERTO_ESCUCHA_INTERRUPT;
int PUERTO_ESCUCHA_IO;
char* ALGORITMO_CORTO_PLAZO;
char* ALGORITMO_INGRESO_A_READY;
double ALFA;
int ESTIMACION_INICIAL;
int TIEMPO_SUSPENSION;
char* LOG_LEVEL;
int TIEMPO_SUSPENSION;
int cant_io;
t_list* cola_new;
t_list* cola_ready;
t_list* cola_exec;
t_list* cola_susp_ready;
t_list* cola_susp_blocked;
t_list* cola_blocked;
t_list* cola_exit;
t_list* cola_io;
t_list* tipos_io;
t_list* dispositivos_io;
t_list* lista_cpus;
t_list* lista_io_en_espera;

pthread_mutex_t mutex_cola_new;
pthread_mutex_t mutex_cola_ready;
pthread_mutex_t mutex_cola_exec;
pthread_mutex_t mutex_cola_blocked;
pthread_mutex_t mutex_cola_susp_blocked;
pthread_mutex_t mutex_cola_susp_ready;
pthread_mutex_t mutex_cola_exit;
pthread_mutex_t mutex_tipos_io;
pthread_mutex_t mutex_cola_io;
pthread_mutex_t mutex_dispositivos_io;
pthread_mutex_t mutex_exec[5];
pthread_mutex_t mutex_cola_bloqueados;
pthread_mutex_t mutex_creacion_de_p;
pthread_mutex_t mutex_lista_cpus;
pthread_mutex_t mutex_pid_actual;
pthread_mutex_t toqueteando_pcbs;
pthread_mutex_t mutex_creacion_hilo;


sem_t sem_largo_plazo;
sem_t sem_corto_plazo;
sem_t nuevo_io;

t_log* kernel_log;

t_log* inicializar_kernel_log(void){
  kernel_log = log_create("kernel.log", "KERNEL", true, LOG_LEVEL_INFO);
  if (kernel_log == NULL) {
    perror("ERROR - NO HAY LOGGER"); //Mensaje de error
    exit(EXIT_FAILURE);
  }


  return kernel_log;
}

t_config* inicializar_kernel_config(char* path) {
  t_config* kernel_config = config_create(path);

  if (kernel_config == NULL) {
    perror("ERROR - NO HAY CONFIG");
    exit(EXIT_FAILURE);  // corta el programa
  }

  PUERTO_ESCUCHA_IO = config_get_int_value(kernel_config, "PUERTO_ESCUCHA_IO");
  IP_MEMORIA = config_get_string_value(kernel_config, "IP_MEMORIA");
  PUERTO_MEMORIA = config_get_int_value(kernel_config, "PUERTO_MEMORIA");
  PUERTO_ESCUCHA_INTERRUPT = config_get_int_value(kernel_config, "PUERTO_ESCUCHA_INTERRUPT");
  PUERTO_ESCUCHA_DISPATCH = config_get_int_value(kernel_config, "PUERTO_ESCUCHA_DISPATCH");
  ALGORITMO_CORTO_PLAZO= config_get_string_value(kernel_config,"ALGORITMO_CORTO_PLAZO");
  ESTIMACION_INICIAL = config_get_int_value(kernel_config, "ESTIMACION_INICIAL");
  ALGORITMO_INGRESO_A_READY = config_get_string_value(kernel_config,"ALGORITMO_INGRESO_A_READY");
  TIEMPO_SUSPENSION=config_get_int_value(kernel_config,"TIEMPO_SUSPENSION");
  ALFA=config_get_double_value(kernel_config, "ALFA");
  //ip_CPU = config_get_string_value(config, "IP_CPU"); // Recibe IO

  return kernel_config;
}

