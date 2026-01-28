#ifndef UTILS_HELLO_H_
#define UTILS_HELLO_H_

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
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
// #include "../../kernel/src/include/estructuras.h"

typedef struct {
  char* ip;
  int puerto;
  char* identificador;
  t_log* logger;
  char* nombre_conexion;
} argumentos_conexion;

typedef struct{
	char* mensaje;
	int puerto;
} argumento_mensaje;

argumentos_conexion* cargar_argumentos(char* ip, t_log* logger, int  puerto, char* identificador, char* nombre_conexion);

int iniciar_servidor(t_log* logger, int puerto);
int crear_conexion(t_log* logger, char* ip, int puerto);
void liberar_conexion(int socket_cliente);
int esperar_cliente(t_log* logger, int socket_servidor);
void enviar_handshake(t_log* logger, int socket_cliente, const char* identificador);


//DEPRECADAS
/* int conectar(char* ip, int puerto); */
/* void saludar(char* quien); */
/* int esperar_conexion(char* puerto,  char* nombre, t_log* logger); */
//int esperar_cliente(int socket_servidor);

//int iniciar_servidor(int puerto, t_log* logger);
/* int aceptar_conexion(int servidor, t_log* logger, char* nombre); */
//int crear_conexion(char *ip, char *puerto);+
/* t_paquete* crear_paquete(op_code codigo_op); */

#endif 


