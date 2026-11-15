# 67-16: el estado de la pantalla Conexión (src/client/ui/hostear.h)

Devolvé `src/client/ui/hostear.h` entero. Todo es agregado: lo que no se nombra acá queda igual, letra por letra (hostear.cpp tiene que seguir compilando sin cambios).

## Cambios
1. Includes de la biblioteca estándar: agregá `<utility>` (en orden alfabético con los demás). Includes propios: agregá `"client/probar_desde_internet.h"` antes de `"client/ui/piezas.h"`, y `"server/firewall.h"` al final de la lista (después de `"common/textos.h"`).
2. Justo antes de `struct PantallaHostear {` agregá:
   ```
   struct RedDelPaso {
     protocolo::ConfigDeRed config;
     Campo puerto{};
     std::vector<red::Placa> placas;
     servidor::EstadoDelFirewall firewall = servidor::EstadoDelFirewall::no_se_sabe;
     servidor::TipoDeRed tipo = servidor::TipoDeRed::no_se_sabe;
     bool sin_upnp = false;
     bool puerto_ocupado = false;
     bool probando = false;
     std::optional<cliente::PruebaDesdeInternet> prueba;
   };

   struct CambioDeRed {
     bool cambio = false;
     bool probar = false;
   };
   ```
3. En `PantallaHostear`, después de `bool solo_con_invitacion = false;`: `RedDelPaso red;`
4. En `Creacion`, al final (después de `bool solo_con_invitacion = false;`): `protocolo::ConfigDeRed red;`
5. En `PedidoHostear`, después de `bool elegir_carpeta = false;` y antes de `PedidoInvitar invitar;`:
   ```
   bool probar = false;
   bool pedir_ip = false;
   std::optional<protocolo::ConfigDeRed> red;
   ```
6. Al final de las declaraciones libres (después de `pregunta_al_salir`), en este orden:
   ```
   void poner_red(RedDelPaso& red, const protocolo::ConfigDeRed& config);
   std::string ip_local(const RedDelPaso& red);
   std::string resumen_de_red(Idioma idioma, const RedDelPaso& red, bool largo);
   float dibujar_puerto_y_placa(Idioma idioma, RedDelPaso& red, bool configurando, CambioDeRed& cambio, float x, float y,
                                float ancho);
   float dibujar_desde_internet(Idioma idioma, RedDelPaso& red, CambioDeRed& cambio,
                                std::optional<std::pair<ImVec2, ImVec2>>& caja, float x, float y, float ancho);
   ```

## Reglas
Sin comentarios. No cambies nada más. Nada de cuerpos de funciones: se escriben en otros pedidos.

## Prueba
`tests/prueba_pantallas_red.cpp`: «Conexión: el estado y los pedidos tienen la forma del contrato».
