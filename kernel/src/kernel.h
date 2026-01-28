#ifndef KERNEL_H
#define KERNEL_H

#include "utils/hello.h"
#include <commons/config.h>
#include <commons/log.h>

extern char* IP_MEMORIA;
extern int PUERTO_MEMORIA;
extern int PUERTO_ESCUCHA_DISPATCH;
extern int PUERTO_ESCUCHA_INTERRUPT;
extern int PUERTO_ESCUCHA_IO;
extern char* ALGORITMO_CORTO_PLAZO;
extern char* ALGORITMO_INGRESO_A_READY;
extern double ALFA;
extern int ESTIMACION_INICIAL;
extern int TIEMPO_SUSPENSION;
extern char* LOG_LEVEL;
extern t_log* kernel_log;

/*typedef enum{
    FIFO,
    PMCP,
    SRT,
    SJF,
}algoritmos_plani;*/ //no hacee falta porquese cmpran directamente

// Funciones para inicializar log y configuración


#endif
