#ifndef TABLAS_H
#define TABLAS_H

#include <commons/collections/list.h>
#include <commons/log.h>
#include <stdint.h>
#include <stdbool.h>

//entrada de tabla de páginas (individual)
typedef struct {
    uint32_t frame;      //numero de frame
    bool presente;       //bit p
    bool modificado;     //bit m
    bool uso;           //bit u
} entrada_tabla_pag;

//tabla de páginas multinivel (puede tener otras tablas)
typedef struct tabla_paginas {
    void** entradas;              //array de punteros (apunta a subtabla o data (depende de ultimo nivel))
    int nivel;                    //nivel en el que estamos
    bool es_nivel_final;          //ultimo nivel (TRUE/FALSE)
} tabla_paginas;


tabla_paginas* crear_tabla_paginas(int nivel, int entradas_por_tabla);
void destruir_tabla_paginas_recursivo(tabla_paginas* tabla);
int crear_estructura_multinivel(tabla_paginas* tabla_raiz, int cantidad_paginas, int* marcos_asignados, t_log* logger);
int obtener_marco_de_pagina(tabla_paginas* tabla_raiz, int numero_pagina, t_log* logger);

/*
MUTEX
*/
extern pthread_mutex_t mutex_tablas_paginas;

#endif

/*
Proceso (PID)
|-> Nivel 0 (RAIZ)
│   --> [0] → Nivel 1
│   --> [1] → Nivel 1  
│   --> [2] → Nivel 1
|---> Nivel 1 (Tabla nivel 1)
        --> [0] → Nivel 2 (final)
        --> [1] → Nivel 2 (final)
        | --> Nivel 2 (Tabla nivel 2)
                --> [0] → Marco físico 0
                --> [1] → Marco físico 1
                --> [2] → Marco físico 2
*/