# Pedido 69-R02: el tope global de anotaciones solo corre cerca de llenarse y no gasta las fichas por bloque

Archivo a devolver entero: `src/relay/servidores.cpp`. No cambia `servidores.h` ni ninguna firma.

## Qué cambiar (solo esto)

1. En `bool TablaDeServidores::cubetas_dejan(const red::Direccion& ip, Instante ahora)`, después del segundo `if (anotaciones_por_bloque_.size() + faltan() > kMaximoCubetasDeAnotar) return false;` y justo antes de la última línea que guarda las cubetas (`for (std::size_t n = 0; n < cuantos; ++n) anotaciones_por_bloque_[llaves[n]] = cubetas[n];`), agregar:
   ```cpp
   if (servidores_.size() >= opciones_.casi_lleno && !nuevas_.tomar(ahora)) return false;
   ```
   Así, si la cubeta global dice que no, las cubetas por bloque (que se descontaron sobre copias) no se guardan, y la global solo cuenta cuando la tabla está cerca de llenarse.

2. En `ResultadoAnotar TablaDeServidores::anotar(...)`, la línea
   `if (!cubetas_dejan(ip, ahora) || !nuevas_.tomar(ahora)) { resultado.anotacion = Anotacion::demasiado_rapido; return resultado; }`
   pasa a ser
   `if (!cubetas_dejan(ip, ahora)) { resultado.anotacion = Anotacion::demasiado_rapido; return resultado; }`.

## Qué no hacer
- No tocar `topes_dejan`, `hay_cuota_para`, el orden del resto de `anotar` ni ninguna otra línea.
- Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_relay_partes.cpp`, caso «Arreglos 69 del relay: el tope global de anotar corre cerca de llenarse y no gasta fichas ajenas», más los casos «La tabla de servidores del relay…», «Las consultas del relay…» y «Los arreglos del relay…», que tienen que seguir pasando.
