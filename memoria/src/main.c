
#include "memoria.h"

int main(int argc, char* argv[]) {
    char* path_config= argv[1];
    t_log* memoria_log = inicializar_log();
    t_config* memoria_config = inicializar_config(path_config);
    inicializar_estructuras(memoria_log);
    data* datos = malloc(sizeof(data)); //logica nueva
    cargar_datos(PUERTO_MEMORIA, memoria_log, datos); //logica nueva
    pthread_t serv_multihilo; //logica nueva
    pthread_create(&serv_multihilo, NULL, (void*)servidor_multihilo, datos); //logica nueva
    getchar(); //logica nueva
    pthread_cancel(serv_multihilo); //logica nueva
    pthread_join(serv_multihilo, NULL); //logica nueva
    free(datos); //logica nueva
    close(server_fd); //logica nueva
    
    destruir_estructuras();
    config_destroy(memoria_config);
    log_destroy(memoria_log);

    return 0;
}
//GANAMOS.