# 67-18: el paso Conexión de verdad en Hostear y en la configuración (src/client/ui/hostear.cpp)

El archivo es grande: devolvé solo los bloques de cambios. Cambiá **solo** lo que dice acá. Los dos paneles ya existen como funciones libres declaradas en `src/client/ui/hostear.h` (te lo paso de contexto): `dibujar_puerto_y_placa`, `dibujar_desde_internet` y `resumen_de_red`. El estado está en `pantalla_.red` (`RedDelPaso`), y el pedido tiene `pedido_.probar`, `pedido_.pedir_ip` y `pedido_.red`.

Estas líneas están en el archivo tal cual, cada una una sola vez:

```cpp
    {Clave::hostear_paso_conexion,
       {Clave::hostear_modem, Clave::hostear_modem_valor}}},
     Clave::hostear_conexion_nota},
  std::string abajo(Paso paso) const {
    return std::string(t(paso != Paso::seguridad ? datos(paso).abajo
    if (std::exchange(pantalla_.dibujado, pantalla_.paso) != pantalla_.paso) {
      case Paso::seguridad:
  void cambiar_nombre() {
  std::string resumen(Paso paso) const {
    if (paso != Paso::seguridad) {
      for (const auto& [clave, etapa] : {std::make_pair(Clave::hostear_red_local, 6),
                             pantalla_.solo_con_invitacion};
```

## Cambios
1. En `kDatos`, la entrada de `Clave::hostear_paso_conexion` ocupa hoy 9 líneas, desde `    {Clave::hostear_paso_conexion,` hasta `     Clave::hostear_conexion_nota},` (en el medio: la ayuda, abajo, resumen, `     6,` y las tres filas que terminan en `{Clave::hostear_modem, Clave::hostear_modem_valor}}},`). Esas 9 líneas pasan a ser una sola:
   `{Clave::hostear_paso_conexion, Clave::hostear_conexion_ayuda, Clave::hostear_conexion_abajo, Clave::hostear_conexion_resumen, 0, kSinFilas, kNada},`
2. En `abajo(Paso paso)`, antes del `return` final: `if (paso == Paso::conexion) { return resumen_de_red(pantalla_.idioma, pantalla_.red, false); }`. En `resumen(Paso paso)`, antes del `if (paso != Paso::seguridad)`: `if (paso == Paso::conexion) { return resumen_de_red(pantalla_.idioma, pantalla_.red, true); }`.
3. En `contenido()`, el `if (std::exchange(pantalla_.dibujado, pantalla_.paso) != pantalla_.paso)` pasa a:
   ```
   const bool entro = std::exchange(pantalla_.dibujado, pantalla_.paso) != pantalla_.paso;
   if (entro) {
     ImGui::SetNextWindowScroll(ImVec2(0, 0));
   }
   ```
   y en el `switch`, antes de `case Paso::seguridad:`:
   ```
   case Paso::conexion:
     pedido_.pedir_ip = pedido_.pedir_ip || entro;
     y = conexion(x, y, ancho);
     break;
   ```
4. Método nuevo, justo antes de `void cambiar_nombre()`:
   ```
   float conexion(float x, float y, float ancho) {
     CambioDeRed cambio;
     const bool lado_a_lado = ancho >= px(900);
     const float mitad = lado_a_lado ? (ancho - px(kHueco)) / 2 : ancho;
     const float fin_puerto =
         seccion(x, y, mitad, t(Clave::hostear_red_titulo), false, [&](float cx, float cy, float interior) {
           return dibujar_puerto_y_placa(pantalla_.idioma, pantalla_.red, pantalla_.configurando, cambio, cx, cy, interior);
         });
     const float fin_internet = seccion(lado_a_lado ? x + mitad + px(kHueco) : x, lado_a_lado ? y : fin_puerto + px(28),
                                        mitad, t(Clave::hostear_red_internet), false,
                                        [&](float cx, float cy, float interior) {
                                          return dibujar_desde_internet(pantalla_.idioma, pantalla_.red, cambio, caja_, cx,
                                                                        cy, interior);
                                        });
     if (cambio.cambio) {
       pedido_.red = pantalla_.red.config;
     }
     pedido_.probar = pedido_.probar || cambio.probar;
     return std::max(fin_puerto, fin_internet);
   }
   ```
5. En `revisar`, la sección `hostear_al_iniciar`: la casilla `hostear_red_local` deja de estar apagada. El `for` queda solo con `hostear_lista_publica` (7) y `hostear_con_windows` (11), y antes del `for`:
   ```
   bool& aparecer = pantalla_.red.config.aparecer_en_red_local;
   if (casilla(t(Clave::hostear_red_local), ImVec2(cx, cy), aparecer)) {
     aparecer = !aparecer;
     pedido_.red = pantalla_.red.config;
   }
   cy += px(46);
   ```
6. En `iniciar()`, `Creacion{...}` lleva al final, después de `pantalla_.solo_con_invitacion`, el campo `pantalla_.red.config`.

## Reglas
Sin comentarios. No cambies nada más (ni includes, ni otras funciones, ni el formato). Sin memcpy/strcpy/sprintf/new/delete.

## Prueba
`tests/prueba_pantallas_red.cpp`: «Conexión en Hostear*».
