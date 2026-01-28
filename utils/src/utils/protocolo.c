#include "protocolo.h"




t_paquete* crear_paquete(op_code codigo_op) {
    t_paquete* paquete = malloc(sizeof(t_paquete));
    paquete->codigo_operacion = codigo_op;
    paquete->buffer = malloc(sizeof(t_buffer));
    paquete->buffer->size = 0;
    paquete->buffer->stream = NULL;
    return paquete;
}

void agregar_a_paquete(t_paquete* paquete, void* valor, int tamanio) {
    paquete->buffer->stream = realloc(paquete->buffer->stream, paquete->buffer->size + tamanio);
    memcpy(paquete->buffer->stream + paquete->buffer->size, valor, tamanio);
    paquete->buffer->size += tamanio;
}

void enviar_paquete(t_paquete* paquete, int socket_cliente) {
    int bytes = sizeof(op_code) + sizeof(int) + paquete->buffer->size;
    void* a_enviar = malloc(bytes);
    int offset = 0;

    memcpy(a_enviar + offset, &(paquete->codigo_operacion), sizeof(op_code));
    offset += sizeof(op_code);
    memcpy(a_enviar + offset, &(paquete->buffer->size), sizeof(int));
    offset += sizeof(int);
    memcpy(a_enviar + offset, paquete->buffer->stream, paquete->buffer->size);

    send(socket_cliente, a_enviar, bytes, 0);
    free(a_enviar);
}

void eliminar_paquete(t_paquete* paquete) {
    free(paquete->buffer->stream);
    free(paquete->buffer);
    free(paquete);
}

t_paquete* recibir_paquete_generico(int socket_cliente) {
    op_code codigo_op;
    int size;


    if (recv(socket_cliente, &codigo_op, sizeof(op_code), MSG_WAITALL) <= 0) {
        printf("Error al recibir codigo de operacion del socket %d\n", socket_cliente);   
        return NULL;
    }
    if (recv(socket_cliente, &size, sizeof(int), MSG_WAITALL) <= 0) {
        printf("Error al recibir size del socket %d\n", socket_cliente);
        return NULL;
    }
    void* buffer = malloc(size);
    if (recv(socket_cliente, buffer, size, MSG_WAITALL) <= 0) {
        free(buffer);
        return NULL;
    }

    t_paquete* paquete = malloc(sizeof(t_paquete));
    paquete->codigo_operacion = codigo_op;
    paquete->buffer = malloc(sizeof(t_buffer));
    paquete->buffer->size = size;
    paquete->buffer->stream = buffer;
    return paquete;
}
/////
t_paquete* recibir_paquete(int socket) {
    t_paquete* paquete = malloc(sizeof(t_paquete));
    int bytes_recibidos;

    bytes_recibidos = recv(socket, &(paquete->codigo_operacion), sizeof(op_code), 0);
    if (bytes_recibidos <= 0) {
        free(paquete);
        return NULL;
    }

    paquete->buffer = malloc(sizeof(t_buffer));
    bytes_recibidos = recv(socket, &(paquete->buffer->size), sizeof(int), 0);
    if (bytes_recibidos <= 0) {
        free(paquete->buffer);
        free(paquete);
        return NULL;
    }

    paquete->buffer->stream = malloc(paquete->buffer->size);
    bytes_recibidos = recv(socket, paquete->buffer->stream, paquete->buffer->size, 0);
    if (bytes_recibidos <= 0) {
        free(paquete->buffer->stream);
        free(paquete->buffer);
        free(paquete);
        return NULL;
    }

    return paquete;
}


//////
// nueva funcion para desempaquetar el PID y PC
pc_pid_proceso_t* desempaquetar_pc_pid(t_paquete* paquete) {
    if (paquete->buffer->size < sizeof(int) * 2) {
        eliminar_paquete(paquete);
        return NULL;
    }
    
    pc_pid_proceso_t* pc_pid = malloc(sizeof(pc_pid_proceso_t));
    int offset = 0;

    memcpy(&(pc_pid->pid), paquete->buffer->stream + offset, sizeof(int));
    offset += sizeof(int);
    memcpy(&(pc_pid->pc), paquete->buffer->stream + offset, sizeof(int));
    offset += sizeof(int);

    eliminar_paquete(paquete);
    return pc_pid;
}