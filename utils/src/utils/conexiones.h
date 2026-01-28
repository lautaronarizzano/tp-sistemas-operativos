/* #ifndef UTILS_CONEXIONES_H_
#define UTILS_CONEXIONES_H_

//CONEXIONES
void* recibir_buffer(int* size, int socket_cliente);
void enviar_mensaje(char* mensaje, int socket_cliente);
void recibir_mensaje( t_log* logger ,int socket_cliente);
void* serializar_paquete(t_paquete* paquete, int bytes);
void crear_buffer(t_paquete* paquete);
//t_list* recibir_paquete(int socket_cliente);

#endif 
 */