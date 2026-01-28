#include <utils/hello.h>
#include <utils/protocolo.h>
#include "io.h"

int main(int argc, char* argv[]) {
    if (argc != 2) {
        printf("Uso: %s [nombre_dispositivo]\n", argv[0]);
        return EXIT_FAILURE;
    }

    char* identificador_io = argv[1];
    t_log* io_log = inicializar_io_log();
    t_config* io_config = inicializar_io_config();

    // Conectarse al Kernel
    int socket_kernel = crear_conexion(io_log, IP_KERNEL, PUERTO_KERNEL);
    enviar_handshake(io_log,socket_kernel,identificador_io);
    if (socket_kernel == -1) {
        log_error(io_log, "No se pudo conectar al Kernel");
        return EXIT_FAILURE;
        liberar_conexion(socket_kernel);
    }
    
    log_info(io_log,"socket kernel  %s iden",identificador_io);
    // HANDSHAKE
    //enviar_handshake(io_log, socket_conexion_kernel, identificador_io);

    t_paquete* paquete = crear_paquete(IO_NOMBRE);
    uint32_t largo = strlen(identificador_io)+1;
    agregar_a_paquete(paquete,&largo ,sizeof(uint32_t));
    agregar_a_paquete(paquete, identificador_io,largo);
    enviar_paquete(paquete,socket_kernel);
    eliminar_paquete(paquete);
    
    log_info(io_log, "Conexión y handshake con kernel exitosa");

        while (1) {
        // Esperar petición del Kernel
        t_paquete* paquete = recibir_paquete_generico(socket_kernel);
        if (!paquete) {
            log_error(io_log, "Error al recibir paquete del Kernel");
            break;
        }

        if (paquete->codigo_operacion == IO_SYS) {
            int offset = 0;
            int pid, duracion;

            // Recibir PID
            memcpy(&pid, paquete->buffer->stream + offset, sizeof(int));
            offset += sizeof(int);

            // Recibir duración
            memcpy(&duracion, paquete->buffer->stream + offset, sizeof(int));
            offset += sizeof(int);

            log_info(io_log, "## PID: %d - Inicio de IO - Tiempo: %d", pid, duracion);

            // Simular operación de IO
            usleep(duracion*1000); // duracion en milisegundos

            // Avisar al Kernel que terminó la IO
            t_paquete* fin_paquete = crear_paquete(FIN_IO);
            agregar_a_paquete(fin_paquete, &pid, sizeof(int));
            enviar_paquete(fin_paquete, socket_kernel);
            eliminar_paquete(fin_paquete);

            log_info(io_log, "## PID: %d - Fin de IO", pid);
        }

        eliminar_paquete(paquete);
    }

    config_destroy(io_config);
    log_destroy(io_log);
    return EXIT_SUCCESS;

}

