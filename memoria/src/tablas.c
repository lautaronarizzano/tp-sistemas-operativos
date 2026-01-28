#include "tablas.h"
#include "memoria.h"
#include <stdlib.h>
#include <commons/log.h>

pthread_mutex_t mutex_tablas_paginas = PTHREAD_MUTEX_INITIALIZER;

//crea tabla de paginas en un nivel x
tabla_paginas* crear_tabla_paginas(int nivel, int entradas_por_tabla) {
    //reserva memoria
    tabla_paginas* tabla = malloc(sizeof(tabla_paginas)); //malloc para estructura tabla_paginas
    if (!tabla) return NULL;        //tear down
    
    //crea array de entradas (puntero a tabla o a entrada)
    tabla->entradas = calloc(entradas_por_tabla, sizeof(void*)); //calloc para n punteros
    if (!tabla->entradas) {        //tear down
        free(tabla);
        return NULL;
    }
    
    //inicializa array de entradas
    tabla->nivel = nivel;
    //inicializa si es nivel final (en vez de ser tabla_paginas* sera entrada_tabla_pag*)
    tabla->es_nivel_final = false;
    
    return tabla;
}

//destruye toda la estructura (es recursivo, por lo que se llama hasta tener la tabla final destruida)
// void destruir_tabla_paginas_recursivo(tabla_paginas* tabla) {
//     int i;
//     if (tabla == NULL) return;        //tear down
//     if (tabla->entradas == NULL) return; //tera down
//     for (i = 0; i < ENTRADAS_POR_TABLA; i++) {
//         if (tabla->entradas[i] != NULL) {
//             printf("\n \n TABLA NIVEL FINAL %d \n \n", tabla->es_nivel_final);
//             if (tabla->es_nivel_final) { //si es ultima...
//                 free(tabla->entradas[i]);
//             } else { //si no se vuelve a llamar
//                 printf("\n \nLlmaada recursiva en nivel %d \n \n", tabla->nivel);
//                 destruir_tabla_paginas_recursivo((tabla_paginas*) tabla->entradas[i]);
//             }
//         }
//     }
//     free(tabla->entradas);
//     free(tabla);
// }

void destruir_tabla_paginas_recursivo(tabla_paginas* tabla) {
    if (tabla == NULL) return;

    for (int i = 0; i < ENTRADAS_POR_TABLA; i++) {
        if (tabla->entradas[i] != NULL) {
            if (tabla->es_nivel_final) {
                // Entrada de tipo entrada_tabla_pag*
                entrada_tabla_pag* entrada = (entrada_tabla_pag*)tabla->entradas[i];
                // Opcional: poner logs si estás debuggeando
                // printf("[DEBUG] Liberando entrada final %p en nivel %d, indice %d\n", entrada, tabla->nivel, i);
                free(entrada);
            } else {
                // Entrada de tipo tabla_paginas*
                tabla_paginas* subtabla = (tabla_paginas*)tabla->entradas[i];
                // printf("[DEBUG] Llamada recursiva en nivel %d, indice %d\n", tabla->nivel, i);
                destruir_tabla_paginas_recursivo(subtabla);
            }
            tabla->entradas[i] = NULL; // Evita punteros colgantes
        }
    }

    // Liberar array de entradas y la propia tabla
    free(tabla->entradas);
    tabla->entradas = NULL;
    free(tabla);
}


//crea estructura multinivel
int crear_estructura_multinivel(tabla_paginas* tabla_raiz, int cantidad_paginas, int* marcos_asignados, t_log* logger) {
    //para cada página del proceso...

    tabla_raiz->es_nivel_final = (CANTIDAD_NIVELES == 1);

    for (int pagina = 0; pagina < cantidad_paginas; pagina++) {
        //calcula indice de cada nivel
        int indices[CANTIDAD_NIVELES]; 
        int resto = pagina;
        //dividir el número de página en índices para cada nivel
        for (int nivel = CANTIDAD_NIVELES - 1; nivel >= 0; nivel--) {
            indices[nivel] = resto % ENTRADAS_POR_TABLA;
            resto /= ENTRADAS_POR_TABLA;
        }
        
        //crea la estructura multinivel (arranca desde raiz (0))
        tabla_paginas* tabla_actual = tabla_raiz;
        
        //recorre niveles menos el ultimo (donde va la data)
        for (int nivel = 0; nivel < CANTIDAD_NIVELES - 1; nivel++) {
            int indice = indices[nivel];
            //chequeo (existe, si no, crear)
            pthread_mutex_lock(&mutex_tablas_paginas);
            if (tabla_actual->entradas[indice] == NULL) {
                tabla_paginas* nueva_tabla = crear_tabla_paginas(nivel + 1, ENTRADAS_POR_TABLA);
                if (!nueva_tabla) {        //tear down
                    log_error(logger, "Error al crear tabla de nivel %d", nivel + 1);
                    return -1;
                }
                
                //esu ltimo nivel?
                nueva_tabla->es_nivel_final = ((nivel + 1) == (CANTIDAD_NIVELES - 1));
                

                //asigna tabla a indice (nivel)
                tabla_actual->entradas[indice] = nueva_tabla;
                
                
                log_info(logger, "Creada tabla nivel %d en índice %d", nivel + 1, indice);
            }
            
            //avanza al sgte nivel
            tabla_actual = (tabla_paginas*)tabla_actual->entradas[indice];
            pthread_mutex_unlock(&mutex_tablas_paginas);
        }
        
        //ultimo nivel == crea ENTRADAS
        int indice_final = indices[CANTIDAD_NIVELES - 1];
        
        //crea entrada con marco asignado
        entrada_tabla_pag* entrada = malloc(sizeof(entrada_tabla_pag));

        if (!entrada) {        //tera down
            log_error(logger, "Error al crear entrada de página");
            return -1;
        }
        
        pthread_mutex_lock(&mutex_tablas_paginas);
        entrada->frame = marcos_asignados[pagina];  //marco asignado
        entrada->presente = true;                   //bit p = 1
        entrada->modificado = false;                //bit m = 0
        entrada->uso = false;                      //bit u = 0
        
        //asigna entrada al ultimo indice (donde va la data)
        tabla_actual->entradas[indice_final] = entrada;
        pthread_mutex_unlock(&mutex_tablas_paginas);

        //armar un string de indices para log
        char indices_str[128] = "";
        int offset = 0;
        for (int i = 0; i < CANTIDAD_NIVELES; i++) {
            offset += snprintf(indices_str + offset, sizeof(indices_str) - offset, "%d%s", indices[i], (i < CANTIDAD_NIVELES - 1) ? "," : "");
        } //el sprintf convierte los indices a string para poder printearlos

        log_info(logger, "Página %d -> Marco %d (índices: %s)", 
                pagina, marcos_asignados[pagina], indices_str);
    
    }
    return 0; //FUNCA !!!
}

//obteniene el marco fisico de una pagina
int obtener_marco_de_pagina(tabla_paginas* tabla_raiz, int numero_pagina, t_log* logger) {
    pthread_mutex_lock(&mutex_tablas_paginas);
    if (!tabla_raiz) {      //tear down
        log_error(logger, "Tabla raíz es NULL");
        pthread_mutex_unlock(&mutex_tablas_paginas);
        return -1;
    }
    
    //declarar indices para cada nivel
    int indices[CANTIDAD_NIVELES];
    int temp_pagina = numero_pagina;
    
    //calcula los indices
    for (int i = CANTIDAD_NIVELES - 1; i >= 0; i--) {
        indices[i] = temp_pagina % ENTRADAS_POR_TABLA;
        temp_pagina /= ENTRADAS_POR_TABLA;
    }
    
    //busca en la estructura multinivel desde raiz 0
    tabla_paginas* tabla_actual = tabla_raiz;
    
    for (int nivel = 0; nivel < CANTIDAD_NIVELES; nivel++) {
        int indice = indices[nivel];
        
        //validacion de indice en rango
        if (indice < 0 || indice >= ENTRADAS_POR_TABLA) {
            log_error(logger, "Índice fuera de rango en nivel %d: %d", nivel, indice);
            pthread_mutex_unlock(&mutex_tablas_paginas);
            return -2;
        }
        
        //validacion de existencia
        if (!tabla_actual->entradas[indice]) {
            log_error(logger, "Entrada NULL en nivel %d, índice %d", nivel, indice);
            pthread_mutex_unlock(&mutex_tablas_paginas);
            return -3;
        }
        
        //nivel final, la entrada es entrada_tabla_pag*
        if (nivel == CANTIDAD_NIVELES - 1) {
            entrada_tabla_pag* entrada = (entrada_tabla_pag*)tabla_actual->entradas[indice];
            if (!entrada->presente) {
                log_error(logger, "Página %d no presente en memoria", numero_pagina);
                pthread_mutex_unlock(&mutex_tablas_paginas);
                return -4;
            }
            pthread_mutex_unlock(&mutex_tablas_paginas);
            return entrada->frame;
        } else {
            // no es nivel final, la entrada es tabla_paginas*
            tabla_actual = (tabla_paginas*)tabla_actual->entradas[indice];
        }
    }
    
    //error navegando la estructura multinivel
    log_error(logger, "Error navegando estructura multinivel para página %d", numero_pagina);
    pthread_mutex_unlock(&mutex_tablas_paginas);
    return -5;
}