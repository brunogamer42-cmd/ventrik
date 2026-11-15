# 67-00b: los dos ayudantes de configuración en servidor.cpp (src/server/servidor.cpp)

El archivo es grande: devolvé solo los bloques de cambios. Solo agregás dos funciones nuevas; ninguna otra línea cambia. Las dos ya están declaradas en `servidor.h` (te lo paso de contexto).

Estas líneas están en el archivo tal cual, cada una una sola vez:

```cpp
void Servidor::pedir_config_de_red(Conexion& conexion, const protocolo::Marco& marco) {
void Servidor::esperar_prueba_de_puerto(Conexion& conexion, const protocolo::Marco& marco) {
```

Justo antes de `void Servidor::pedir_config_de_red(Conexion& conexion, const protocolo::Marco& marco) {` (con una línea en blanco entre medio) agregá, tal cual:
```cpp
std::optional<std::uint32_t> Servidor::permiso_para_configurar(Conexion& conexion, TipoMensaje pedido) {
  const auto yo = registrado_de(conexion.clave);
  if (!conexion.es_dueno() || (yo != registrados_.end() && pide_segundo_paso(yo->guardado) &&
                               !conexion.segundo_paso_listo(*yo) && !conexion.puede_configurar)) {
    negar(conexion, pedido, MotivoNegado::sin_permiso);
    return std::nullopt;
  }
  return conexion.id;
}

void Servidor::avisar_config_de_red() {
  protocolo::ConfigDeRedDelServidor respuesta;
  respuesta.config = config_red_;
  respuesta.estado.relay = puente_.estado();
  respuesta.estado.upnp = estado_upnp_;
  respuesta.estado.ip_del_modem = ip_del_modem_;
  for (auto& otra : conexiones_) {
    if (otra->estado == Estado::conectada && !otra->terminar && otra->es_dueno()) {
      encolar(*otra, respuesta);
    }
  }
}
```

## Reglas
Sin comentarios. Sin memcpy/strcpy/sprintf/new/delete. No cambies ninguna otra función, include ni línea.

## Prueba
`tests/prueba_servidor_red.cpp`: «Crear una invitación se le niega*» (sirve para compilar el servidor).
