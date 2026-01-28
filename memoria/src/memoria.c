#include "memoria.h"
#include "memoria_usuario.h"
#include "tablas.h"
#include <stdio.h>
#include <stdlib.h>
#include <commons/string.h>
#include "../../utils/src/utils/hello.h"

int PUERTO_MEMORIA;
int TAM_MEMORIA;
int TAM_PAGINA;
int ENTRADAS_POR_TABLA;
int CANTIDAD_NIVELES;
int RETARDO_MEMORIA;
char* PATH_SWAPFILE;
int RETARDO_SWAP;
char* LOG_LEVEL;
char* DUMP_PATH;
char* PATH_INSTRUCCIONES;
int server_fd; //logica nueva

t_list* lista_procesos;
t_bitarray* bitmap_marcos;
char* bitmap_bits;
void* espacio_usuario;
pthread_mutex_t acc_lista_proc = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t mutex_bitmap_marcos = PTHREAD_MUTEX_INITIALIZER;


//Inicializa el logger de memoria
t_log* inicializar_log(void) {
  t_log* memoria_log = log_create("memoria.log", "MEMORIA", true, LOG_LEVEL_INFO); // Crea .log
  if (memoria_log == NULL) {
    perror("ERROR - NO HAY LOGGER"); //Mensaje de error
    exit(EXIT_FAILURE);  // corta el programa
  }
  log_info(memoria_log, "----------LOG MODULO MEMORIA----------");
  return memoria_log;
}

//Inicializa la config de memoria
t_config* inicializar_config(char* path_config) {
  t_config* memoria_config = config_create(path_config);

  if (memoria_config == NULL) {     //tear down
    perror("ERROR - NO HAY CONFIG");
    exit(EXIT_FAILURE);  // corta el programa
  }
  
  PUERTO_MEMORIA = config_get_int_value(memoria_config, "PUERTO_MEMORIA");
  TAM_MEMORIA = config_get_int_value(memoria_config, "TAM_MEMORIA");
  TAM_PAGINA = config_get_int_value(memoria_config, "TAM_PAGINA");
  ENTRADAS_POR_TABLA = config_get_int_value(memoria_config, "ENTRADAS_POR_TABLA");
  CANTIDAD_NIVELES = config_get_int_value(memoria_config, "CANTIDAD_NIVELES");
  RETARDO_MEMORIA = config_get_int_value(memoria_config, "RETARDO_MEMORIA");
  PATH_SWAPFILE = config_get_string_value(memoria_config, "PATH_SWAPFILE");
  RETARDO_SWAP = config_get_int_value(memoria_config, "RETARDO_SWAP");
  LOG_LEVEL = config_get_string_value(memoria_config, "LOG_LEVEL");
  DUMP_PATH = config_get_string_value(memoria_config, "DUMP_PATH");
  PATH_INSTRUCCIONES = config_get_string_value(memoria_config, "PATH_INSTRUCCIONES");

  return memoria_config;
}

//Carga argumentos para el hilo de servidor
argumentos_servidor_memoria* cargar_argumentos_m(t_log* logger, int puerto){
  argumentos_servidor_memoria* argumentos = malloc(sizeof(argumentos_servidor_memoria));
  argumentos->logger = logger;
  argumentos->socket_cliente = puerto;

  return argumentos;
}

//Reserva e inicializa el espacio de usuario (RAM) 
void inicializar_espacio_usuario(t_log* logger) {
  espacio_usuario = malloc(TAM_MEMORIA);
  if(!espacio_usuario){ //tear down
    log_error(logger, "Error al reservar el espacio de usuario.");
    exit(EXIT_FAILURE);
  }
  memset(espacio_usuario, 0, TAM_MEMORIA); // Inicializa el espacio de usuario a cero
}

//Libera el espacio de usuario reservado (RAM)
void destruir_espacio_usuario(void) {
  free (espacio_usuario);
}

//Inicializa las estructuras principales del modulo (memoria, bitmap, lista de procesos, swap)
void inicializar_estructuras (t_log* logger){
  
  inicializar_espacio_usuario(logger); // Reserva espacio de usuario
  int cant_marcos = TAM_MEMORIA / TAM_PAGINA;
  bitmap_bits = calloc(1, cant_marcos / 8 + 1);
  bitmap_marcos = bitarray_create_with_mode (bitmap_bits, cant_marcos/8 + 1, LSB_FIRST);
  log_info(logger, "Bitmap inicializado con %d marcos libres", cant_marcos);
  lista_procesos = list_create();
  inicializar_swap(PATH_SWAPFILE, TAM_MEMORIA);

} 

void destruir_proceso_completo(void* proceso_ptr) {
    proceso_mem* proc = (proceso_mem*)proceso_ptr;
    //liberar instrucciones
    pthread_mutex_lock(&proc->mutex_proc);    
    for (int i = 0; i < proc->cantidad_instrucciones; i++) {
        free(proc->instrucciones[i]);
    }
    free(proc->instrucciones);
    //liberar estructura multinivel


    pthread_mutex_lock(&mutex_tablas_paginas);
    //destruir_tabla_paginas_recursivo(proc->tabla_principal);
  if(proc->tabla_principal != NULL){
   destruir_tabla_paginas_recursivo(proc->tabla_principal);
   proc->tabla_principal = NULL;
}
    pthread_mutex_unlock(&mutex_tablas_paginas);
    
    pthread_mutex_unlock(&proc->mutex_proc);
    
    //liberar marcos y métricas
    free(proc->marcos_asignados);
    destruir_metricas(proc->metricas);
    //liberar estructura del proceso
    free(proc);
}

//Libera todas las estructuras creadas
void destruir_estructuras (void){
  destruir_espacio_usuario();
  bitarray_destroy(bitmap_marcos);
  free(bitmap_bits);
  pthread_mutex_lock(&acc_lista_proc);
  list_destroy_and_destroy_elements(lista_procesos, destruir_proceso_completo);
  pthread_mutex_unlock(&acc_lista_proc);
  finalizar_swap();
}


//Funcion que ejecuta cada hilo de cliente para atender peticiones
void* hilo_cliente(void* arg){
  argumentos_servidor_memoria* datos = (argumentos_servidor_memoria*) arg;
  int socket_cliente = datos->socket_cliente;
  t_log* logger = datos->logger;
  op_code codigo_operacion = datos->codigo_operacion;
  free(datos);
  
  log_info(logger, "Se creó el hilo cliente para el socket %d", socket_cliente);
  
  if(codigo_operacion == KERNEL){
    //conexión efímera
    atender_peticion(socket_cliente, logger);
  } else if (codigo_operacion == CPU){
    //conexión persistente
    while(atender_peticion(socket_cliente, logger));
  }

  close (socket_cliente);
  return NULL;
}

void cargar_datos(int puerto, t_log* logger, data* datos){ //logica nueva
  datos->puerto = puerto;
  datos->logger = logger;
}

//Lanza el servidor multihilo, acepta conexiones y crea hilos para cada cliente
void* servidor_multihilo(data* datos){

  t_log* logger = datos->logger;
  int puerto = datos->puerto;
  server_fd = iniciar_servidor(logger,puerto); //logica nueva

  while (1){
    int socket_cliente = accept(server_fd, NULL, NULL);
    if (socket_cliente == -1){ //tear down
      log_error(logger, "Error en accept()");
      continue;
    }

    argumentos_servidor_memoria* datos = malloc(sizeof(argumentos_servidor_memoria));
    datos->socket_cliente = socket_cliente;
    datos->logger = logger;
    recv(socket_cliente, &datos->codigo_operacion, sizeof(op_code), 0);
    
    if(datos->codigo_operacion == KERNEL){
      log_info(logger, "## Kernel Conectado - FD del socket: %d", socket_cliente);

      pthread_t hilo;
      pthread_create(&hilo, NULL, hilo_cliente, datos);
      pthread_detach(hilo);

    } else if (datos->codigo_operacion == CPU){
      log_info(logger, "## CPU Conectado - FD del socket: %d", socket_cliente);

      pthread_t hilo;
      pthread_create(&hilo, NULL, hilo_cliente, datos);
      pthread_detach(hilo);

    } else { //tear down
      log_error(logger, "Operación desconocida: %d", datos->codigo_operacion);
      free(datos);
      close(socket_cliente);
      continue;
    }
  }
}

//Carga instrucciones de pseudocodigo de un proceso desde un archivo
char** cargar_instrucciones(char* nombreProc, int* cantidad, t_log* logger){

  char path[256];
  snprintf(path, sizeof(path), "%s/%s", PATH_INSTRUCCIONES, nombreProc);
  
  FILE* archivo = fopen(path, "r");

  if(!archivo){       //tear down
    log_error(logger, "No se pudo abrir el script de %s", nombreProc);
    return NULL;
  } 
  
  char** instrucciones = NULL; 
  char buffer [256];
  int cont = 0;

  while (fgets(buffer, sizeof(buffer), archivo)) {
    char* buffer_ptr = strdup(buffer);  // Crear copia dinámica
    if (!buffer_ptr) {       //tear down
      log_error(logger, "Error al crear copia de buffer");
      fclose(archivo);
      return NULL;
    }
    string_trim_right(&buffer_ptr); 
    char** auxInstrucciones = realloc(instrucciones, sizeof(char*) * (cont + 1));
    if (!auxInstrucciones) {       //tear down
      log_error(logger, "Error al reservar memoria para instrucciones");
      free(buffer_ptr);
      for(int i = 0; i < cont; i++){
        free(instrucciones[i]); 
      }
      free(instrucciones);
      fclose(archivo);
      return NULL;
    }
    instrucciones = auxInstrucciones;
    instrucciones[cont] = buffer_ptr;  // Usar directamente buffer_ptr (ya es dinámico)
    cont++;
  }

  fclose(archivo);
  *cantidad = cont;
  return instrucciones;

}

//Reserva marcos libres para un proceso y los guarda
int reservar_marcos_para_proceso(int cantidad_paginas, int* marcos_asignados){
  pthread_mutex_lock(&mutex_bitmap_marcos);
  int marcos_libres = 0;
  int total_marcos = TAM_MEMORIA / TAM_PAGINA;

  for (int i = 0; i < total_marcos && marcos_libres < cantidad_paginas; i++){
    if(!bitarray_test_bit(bitmap_marcos, i)){
      marcos_asignados[marcos_libres] = i;
      marcos_libres++;
    }
  }

  if (marcos_libres < cantidad_paginas) { //tear down
      pthread_mutex_unlock(&mutex_bitmap_marcos);
      return 0;
  }

  for(int i = 0; i < cantidad_paginas; i++){
    bitarray_set_bit(bitmap_marcos, marcos_asignados[i]);
  }

  pthread_mutex_unlock(&mutex_bitmap_marcos);
  return 1;
}

//Libera marcos asignados
void liberar_marcos_de_proceso(int* marcos_asignados, int cantidad_paginas){
  pthread_mutex_lock(&mutex_bitmap_marcos);
  for(int i = 0; i < cantidad_paginas; i++){
    bitarray_clean_bit(bitmap_marcos, marcos_asignados[i]);
  }
  pthread_mutex_unlock(&mutex_bitmap_marcos);
}

//Obtiene el puntero al inicio de una pagina
void* obtener_pagina_de_memoria(proceso_mem* proc, int pagina, t_log* logger) {

  pthread_mutex_lock(&proc->mutex_proc);
  int marco = obtener_marco_de_pagina(proc->tabla_principal, pagina, logger);
  pthread_mutex_unlock(&proc->mutex_proc);
  
  if (marco == -1) {     //tear down
    log_error(logger, "Error obteniendo marco para página %d del proceso PID %d", pagina, proc->pid);
    return NULL;
  }
  return espacio_usuario + marco * TAM_PAGINA;
}

//Atiende la inicializacion de un nuevo proceso (Carga instrucciones, reserva recursos y agrega a la lista)
void  manejo_init_proc (int socket_cliente, t_log* logger, t_paquete* paquete){
  int pid, tamanioProc, tamanioNomb;
  char* nombreProc;
  int offset = 0;
  memcpy(&pid, paquete->buffer->stream + offset, sizeof(int));
  offset += sizeof(int);
  memcpy(&tamanioProc, paquete->buffer->stream + offset, sizeof(int));
  offset += sizeof(int);
  memcpy(&tamanioNomb, paquete->buffer->stream + offset, sizeof(int));
  offset += sizeof(int);
  nombreProc = malloc(tamanioNomb);
  if (!nombreProc) {     //tear down
    log_error(logger, "Error al reservar memoria para nombreProc");
    return;
  }
  memcpy(nombreProc, paquete->buffer->stream + offset, tamanioNomb);
  offset += tamanioNomb;
  
  //Crear estructura del proceso
  proceso_mem* proc = malloc(sizeof(proceso_mem));
  proc->pid = pid;
  proc->metricas = crear_metricas(pid);
  proc->instrucciones = cargar_instrucciones (nombreProc, &proc->cantidad_instrucciones, logger);
  pthread_mutex_init(&proc->mutex_proc, NULL);
  
 
  if (!proc->instrucciones){    //Tear down
    int fail = -1;
    send (socket_cliente, &fail, sizeof(int), 0);
    log_error(logger, "No se pudieron cargar instrucciones para PID %d", pid);
    destruir_metricas(proc->metricas);
    free(nombreProc);
    free (proc);
    return;
  }

  //Calcular páginas necesarias para el proceso
  int cantidad_paginas = (tamanioProc + TAM_PAGINA - 1) / TAM_PAGINA;
  log_info(logger, "Proceso PID %d necesita %d páginas para %d bytes", pid, cantidad_paginas, tamanioProc);

  //Reservar marcos físicos para las páginas
  proc->marcos_asignados = malloc(sizeof(int) * cantidad_paginas);
  if(!proc->marcos_asignados){
    int fail = -7;
    send(socket_cliente, &fail, sizeof(int), 0);
    log_error(logger, "Error al reservar memoria para marcos_asignados del PID %d", pid);
    return;
  }
  proc->cantidad_paginas = cantidad_paginas;  // Guardar la cantidad real

  if (!proc->marcos_asignados) {  //tear down
    log_error(logger, "Error al reservar memoria para marcos_asignados");
    int fail = -1;
    send(socket_cliente, &fail, sizeof(int), 0);
    for(int i = 0; i < proc->cantidad_instrucciones; i++){
      free(proc->instrucciones[i]);
    }
    free(proc->instrucciones);
    destruir_metricas(proc->metricas);
    free(nombreProc);
    free(proc);
    return;
  }

  if (!reservar_marcos_para_proceso(cantidad_paginas, proc->marcos_asignados)) {  //tear down
    int resp = -2;
    send(socket_cliente, &resp, sizeof(int), 0);
    log_error(logger, "No hay espacio suficiente para crear el proceso PID %d", pid);
    for(int i = 0; i < proc->cantidad_instrucciones; i++){
      free(proc->instrucciones[i]);
    }
    free(proc->instrucciones);
    destruir_metricas(proc->metricas);
    free(proc->marcos_asignados);
    free(nombreProc);
    free(proc);
    return;
  }

  //Crear estructura de paginación multinivel
  tabla_paginas* tabla_raiz = crear_tabla_paginas(0, ENTRADAS_POR_TABLA);
  

  if (!tabla_raiz) {  //tear down
    log_error(logger, "Error al crear tabla raíz para PID %d", pid);
    int fail = -1;
    send(socket_cliente, &fail, sizeof(int), 0);
    pthread_mutex_lock(&proc->mutex_proc);
    liberar_marcos_de_proceso(proc->marcos_asignados, cantidad_paginas);
    pthread_mutex_unlock(&proc->mutex_proc);
    for(int i = 0; i < proc->cantidad_instrucciones; i++){
      free(proc->instrucciones[i]);
    }
    free(proc->instrucciones);
    destruir_metricas(proc->metricas);
    free(proc->marcos_asignados);
    free(nombreProc);
    free(proc);
    
    return;
  }
  
  // Configurar tabla raíz
  tabla_raiz->es_nivel_final = (CANTIDAD_NIVELES == 1);
  proc->tabla_principal = tabla_raiz;

  //Crear toda la estructura multinivel (c/tear down)

  if (crear_estructura_multinivel(tabla_raiz, cantidad_paginas, proc->marcos_asignados, logger) != 0) {
    log_error(logger, "Error al crear estructura multinivel para PID %d", pid);
    int fail = -1;
    send(socket_cliente, &fail, sizeof(int), 0);

    pthread_mutex_lock(&proc->mutex_proc);

    pthread_mutex_lock(&mutex_tablas_paginas);
    //destruir_tabla_paginas_recursivo(tabla_raiz);
    if(proc->tabla_principal != NULL){
   destruir_tabla_paginas_recursivo(proc->tabla_principal);
   proc->tabla_principal = NULL;
}
    pthread_mutex_unlock(&mutex_tablas_paginas);
    
    pthread_mutex_unlock(&proc->mutex_proc);

    pthread_mutex_lock(&proc->mutex_proc);
    liberar_marcos_de_proceso(proc->marcos_asignados, cantidad_paginas);
    pthread_mutex_unlock(&proc->mutex_proc);
    
    for(int i = 0; i < proc->cantidad_instrucciones; i++){
      free(proc->instrucciones[i]);
    }
    free(proc->instrucciones);
    destruir_metricas(proc->metricas);
    free(proc->marcos_asignados);
    free(nombreProc);
    free(proc);
    return;
  }

  //Agregar proceso a la lista global
  pthread_mutex_lock(&acc_lista_proc);
  list_add(lista_procesos, proc);
  pthread_mutex_unlock(&acc_lista_proc);

 //Enviar ok
  int ok = 0;
  send (socket_cliente, &ok, sizeof(int),0);
  log_info(logger, "## PID: %d - Proceso Creado - Tamaño: %d páginas", 
           pid, cantidad_paginas);

  //Liberar memoria temporal
  free(nombreProc);
}

//Atiende la suspension de un proceso (Guarda paginas en swap y libera marcos))
void manejo_suspender_proc (int socket_cliente, t_log* logger, t_paquete* paquete){
  int pid;
  int offset = 0;
  memcpy(&pid, paquete->buffer->stream + offset, sizeof(int));
  offset += sizeof(int);

  pthread_mutex_lock(&acc_lista_proc);
  proceso_mem* proc = NULL;
  for (int i = 0; i < list_size(lista_procesos); i++){
    proceso_mem* p = list_get(lista_procesos, i);
    if(p->pid == pid){
      proc = p;
      break;
    }
  }
  pthread_mutex_unlock(&acc_lista_proc);

  if(!proc){     //tear down
    int fail = -1;
    send(socket_cliente, &fail, sizeof(int), 0);
    log_error(logger, "No se encontro el proceso PID %d para suspender", pid);
    return;
  }

  int cantidad_paginas = proc->cantidad_paginas;

  for(int i = 0; i < cantidad_paginas; i++){
    void* buffer_pagina = obtener_pagina_de_memoria(proc, i, logger);
    if (!buffer_pagina) {     //tear down
      int fail = -2;
      send(socket_cliente, &fail, sizeof(int), 0);
      log_error(logger, "Error al obtener página %d de PID %d", i, pid);
      return;
    }
    if (!escribir_pagina_en_swap(pid, i, buffer_pagina, TAM_PAGINA)){     //tear down
      int fail = -3;
      send(socket_cliente, &fail, sizeof(int), 0);
      log_error(logger, "Error al escribir pagina %d de PID %d en SWAP", i, pid);
      return;
    }
    inc_bajadas_swap(proc->metricas);
  }
  
  pthread_mutex_lock(&proc->mutex_proc);
  liberar_marcos_de_proceso(proc->marcos_asignados, cantidad_paginas);
  pthread_mutex_unlock(&proc->mutex_proc);
  

  usleep(RETARDO_SWAP * 1000);
  int ok = 0;
  send(socket_cliente, &ok, sizeof(int), 0);

  log_info(logger, "## PID: %d - Proceso Suspendido (paginas guardadas en swap y marcos liberados)", pid);

}

//Atiende la des-suspension de un proceso (Trae paginas de swap a memoria, reserva recursos y actualiza)
void manejo_desuspender_proc(int socket_cliente, t_log* logger, t_paquete* paquete){
  int pid;
  int offset = 0;
  memcpy(&pid, paquete->buffer->stream + offset, sizeof(int));
  offset += sizeof(int);

  pthread_mutex_lock(&acc_lista_proc);
  proceso_mem* proc = NULL;
  for (int i = 0; i < list_size(lista_procesos); i++){
    proceso_mem* p = list_get(lista_procesos, i);
    if(p->pid == pid){
      proc = p;
      break;
    }
  }
  pthread_mutex_unlock(&acc_lista_proc);

  if(!proc){     //tear down
    int fail = -1;
    send (socket_cliente, &fail, sizeof(int), 0);
    log_error(logger, "No se encontro el proceso PID %d para des-suspender", pid);
    return;
  }

  int cantidad_paginas = proc->cantidad_paginas;

  pthread_mutex_lock(&proc->mutex_proc);

  if(proc->marcos_asignados){
    free (proc->marcos_asignados);
  }
  proc->marcos_asignados = malloc(sizeof(int) * cantidad_paginas);
  
  pthread_mutex_unlock(&proc->mutex_proc);

  //Reserva en MP
  pthread_mutex_lock(&proc->mutex_proc);
  if(!reservar_marcos_para_proceso(cantidad_paginas, proc->marcos_asignados)){     //tear down
    int fail = -2;
    send(socket_cliente, &fail, sizeof(int), 0);
    log_error(logger, "No hay espacio suficiente para des-suspender PID %d", pid);
    free (proc->marcos_asignados);
  
    proc->marcos_asignados = NULL;
    pthread_mutex_unlock(&proc->mutex_proc);
    return;
  }
  pthread_mutex_unlock(&proc->mutex_proc);

  //Trae cada pagina de swap a MP
  for (int i = 0; i < cantidad_paginas; i++){
    void* buffer_pagina = obtener_pagina_de_memoria(proc, i, logger);
    
    if (!buffer_pagina) { //tear down
      int fail = -3;
      send(socket_cliente, &fail, sizeof(int), 0);
      log_error(logger, "Error al obtener página %d de PID %d", i, pid);
      pthread_mutex_lock(&proc->mutex_proc);
      liberar_marcos_de_proceso(proc->marcos_asignados, cantidad_paginas);
      pthread_mutex_unlock(&proc->mutex_proc);
      free(proc->marcos_asignados);

      pthread_mutex_lock(&proc->mutex_proc);
      proc->marcos_asignados = NULL;
      pthread_mutex_unlock(&proc->mutex_proc);
      
      return;
    }
    if(!leer_pagina_de_swap(pid, i, buffer_pagina, TAM_PAGINA)){     //tear down
      int fail = -4;
      send (socket_cliente, &fail, sizeof(int), 0);
      log_error(logger, "Error al leer pagina %d de PID %d desde swap", i, pid);
      
      pthread_mutex_lock(&proc->mutex_proc);
      liberar_marcos_de_proceso(proc->marcos_asignados, cantidad_paginas);
      pthread_mutex_unlock(&proc->mutex_proc);
      
      free(proc->marcos_asignados);
      
      pthread_mutex_lock(&proc->mutex_proc);
      proc->marcos_asignados = NULL;
      pthread_mutex_unlock(&proc->mutex_proc);
      
      return;
    }
    inc_subidas_memoria(proc->metricas);
  }

  // Limpiar estructura multinivel anterior y crear nueva
  
  pthread_mutex_lock(&proc->mutex_proc);

  pthread_mutex_lock(&mutex_tablas_paginas);
  if(proc->tabla_principal != NULL){
   destruir_tabla_paginas_recursivo(proc->tabla_principal);
   proc->tabla_principal = NULL;
  }
  pthread_mutex_unlock(&mutex_tablas_paginas);  

  proc->tabla_principal = crear_tabla_paginas(0, ENTRADAS_POR_TABLA);

  pthread_mutex_unlock(&proc->mutex_proc);
  
  if (!proc->tabla_principal) {     //tear down
    int fail = -5;
    send(socket_cliente, &fail, sizeof(int), 0);
    log_error(logger, "Error al crear tabla raíz para PID %d", pid);
    pthread_mutex_lock(&proc->mutex_proc);
    liberar_marcos_de_proceso(proc->marcos_asignados, cantidad_paginas);
    pthread_mutex_unlock(&proc->mutex_proc);
    free(proc->marcos_asignados);
    pthread_mutex_lock(&proc->mutex_proc);
    proc->marcos_asignados = NULL;
     pthread_mutex_unlock(&proc->mutex_proc);
    return;
  }

  // Recrear estructura multinivel con los nuevos marcos
  if (crear_estructura_multinivel(proc->tabla_principal, cantidad_paginas, proc->marcos_asignados, logger) != 0) {     //tear down
    int fail = -6;
    send(socket_cliente, &fail, sizeof(int), 0);
    log_error(logger, "Error al recrear estructura multinivel para PID %d", pid);
    pthread_mutex_lock(&proc->mutex_proc);

    pthread_mutex_lock(&mutex_tablas_paginas);
    //destruir_tabla_paginas_recursivo(proc->tabla_principal);
    if(proc->tabla_principal != NULL){
      destruir_tabla_paginas_recursivo(proc->tabla_principal);
      proc->tabla_principal = NULL;
    } 
    pthread_mutex_unlock(&mutex_tablas_paginas);
    
    pthread_mutex_unlock(&proc->mutex_proc);

    pthread_mutex_lock(&proc->mutex_proc);
    liberar_marcos_de_proceso(proc->marcos_asignados, cantidad_paginas);
    pthread_mutex_unlock(&proc->mutex_proc);
    free(proc->marcos_asignados);
     pthread_mutex_lock(&proc->mutex_proc);
    proc->marcos_asignados = NULL;
     pthread_mutex_unlock(&proc->mutex_proc);
    return;
  }

  //Libera paginas en swap
  eliminar_paginas_de_proceso_en_swap(pid);
  usleep(RETARDO_SWAP * 1000);

  int ok = 0;
  send(socket_cliente, &ok, sizeof(int), 0);
  log_info(logger, "## PID: %d - Proceso Des-suspendido (paginas traidas de swap a memoria principal)", pid);
}

//Atiende el pedido de instruccion de la CPU (Busca y envia la instruccion correspondeinte al PC)
void manejo_pedir_instruccion(int socket_cliente, t_log* logger, t_paquete* paquete){
  int pid, pc;
  int offset = 0;
  
  memcpy(&pc, paquete->buffer->stream + offset, sizeof(int));
  offset += sizeof(int);
  memcpy(&pid, paquete->buffer->stream + offset, sizeof(int));
  offset += sizeof(int);

  proceso_mem* proc = buscar_proceso_por_pid(pid);
  if(!proc){     //tear down
    int fail = -1;
    send(socket_cliente, &fail, sizeof(int), 0);
    log_error(logger, "No se encontro el proceso PID %d al pedir instruccion", pid);
    return;
  }

  if(pc < 0 || pc >= proc->cantidad_instrucciones){     //tear down
    int fail = -2;
    send(socket_cliente, &fail, sizeof(int), 0);
    log_error(logger, "PC %d fuera de rango para PID %d", pc, pid);
    return;
  }
  pthread_mutex_lock(&proc->mutex_proc);
  char* instruccion = proc->instrucciones[pc];
  pthread_mutex_unlock(&proc->mutex_proc);
  int tamInstruccion = strlen(instruccion) + 1;
  usleep(RETARDO_MEMORIA * 1000);

  t_paquete* paqueteEnviado = crear_paquete(OP_PEDIR_INSTRUCCION);
  agregar_a_paquete(paqueteEnviado, &tamInstruccion, sizeof(int));
  agregar_a_paquete(paqueteEnviado, instruccion, tamInstruccion); 
  enviar_paquete(paqueteEnviado, socket_cliente);
  eliminar_paquete(paqueteEnviado);

  inc_instrucciones(proc->metricas);
  log_info(logger, "## PID: %d - Obtener instrucción: %d - Instrucción: %s", 
           pid, pc, instruccion);

}

//Atiende la finalizacion de un proceso (Libera recursos y elimina de lista)
void manejo_finalizar_proc (int socket_cliente, t_log* logger, t_paquete* paquete){
  int pid;
  
  int offset = 0;
  memcpy(&pid, paquete->buffer->stream + offset, sizeof(int));
  offset += sizeof(int);

  pthread_mutex_lock(&acc_lista_proc);
  proceso_mem* proc = NULL;
  int index = -1;
  for (int i = 0; i < list_size(lista_procesos); i++) {
    proceso_mem* p = list_get(lista_procesos, i);
    if (p->pid == pid) {
      proc = p;
      index = i;
      break;
    }
  }
  if (proc) {
    list_remove(lista_procesos, index);
  }
  pthread_mutex_unlock(&acc_lista_proc);

  if (!proc) {     //tear down
    int resp = -1;
    send(socket_cliente, &resp, sizeof(int), 0);
    return;
  }

  // Liberar marcos
  pthread_mutex_lock(&proc->mutex_proc);
  liberar_marcos_de_proceso(proc->marcos_asignados, proc->cantidad_paginas);
  pthread_mutex_unlock(&proc->mutex_proc);

  eliminar_paginas_de_proceso_en_swap(pid);
  // Liberar instrucciones
  pthread_mutex_lock(&proc->mutex_proc);
  for (int i = 0; i < proc->cantidad_instrucciones; i++)
    free(proc->instrucciones[i]);
  free(proc->instrucciones);

  // Liberar metricas y tabla
  mostrar_metricas_log(proc->metricas, logger);
  destruir_metricas(proc->metricas);

  pthread_mutex_lock(&mutex_tablas_paginas);
  //destruir_tabla_paginas_recursivo(proc->tabla_principal)
  if(proc->tabla_principal != NULL){
   destruir_tabla_paginas_recursivo(proc->tabla_principal);
   proc->tabla_principal = NULL;
}
  pthread_mutex_unlock(&mutex_tablas_paginas);

  pthread_mutex_unlock(&proc->mutex_proc);

  free(proc->marcos_asignados);
  free(proc);

  

  int resp = 0; // OK
  send(socket_cliente, &resp, sizeof(int), 0);
}

//Atiende una peticion recibida por el socket con el switch case dependiendo de lo que se pida
int atender_peticion(int socket_cliente, t_log* logger) {
  t_paquete* paqueteRecibido = recibir_paquete_generico(socket_cliente);

  if(!paqueteRecibido) { //tear down
   log_info(logger, "No se recibieron mas paquetes de %d", socket_cliente);
   return 0;
  }
  switch (paqueteRecibido->codigo_operacion) {
    case INIT_PROC_SYS:
      manejo_init_proc(socket_cliente, logger, paqueteRecibido);
      break;
    case OP_PEDIR_INSTRUCCION:
      manejo_pedir_instruccion(socket_cliente, logger, paqueteRecibido);
      break;
    case SUSPEND_PROC:
      manejo_suspender_proc(socket_cliente, logger, paqueteRecibido);
      break;
    case DESUSPEND_PROC:
      manejo_desuspender_proc(socket_cliente, logger, paqueteRecibido);
      break;
    case READ:
      manejo_leer_memoria(socket_cliente, logger, paqueteRecibido);
      break;
    case WRITE:
      manejo_escribir_memoria(socket_cliente, logger, paqueteRecibido);
      break;
    case DUMP_MEMORY_SYS:
      manejo_memory_dump(socket_cliente, logger, paqueteRecibido);
      break;
    case FIN_PROC_SYS:
      manejo_finalizar_proc(socket_cliente, logger, paqueteRecibido);
      break;
    case SOLICITUD_MARCO_MEMORIA:
      manejo_solicitud_marco(socket_cliente, logger, paqueteRecibido);
      break;
    default:
      log_error(logger, "Código de operación desconocido: %d", paqueteRecibido->codigo_operacion);
    }
    
    eliminar_paquete(paqueteRecibido);
    return 1;
}

/*
marginalizar conexiones segun OP_CODE = KERNEL, CPU
if(KERNEL){
atender_peticion();
break;
} else if (CPU){
atender_peticion();
}
*/
