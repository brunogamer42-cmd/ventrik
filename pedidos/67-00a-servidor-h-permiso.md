# 67-00a: dos ayudantes nuevos en la clase Servidor (src/server/servidor.h)

Devolvé `src/server/servidor.h` entero. Solo agregás dos declaraciones; lo demás queda igual, letra por letra.

Justo después de la línea `  void pedir_config_de_red(Conexion& conexion, const protocolo::Marco& marco);` agregá:
```cpp
  std::optional<std::uint32_t> permiso_para_configurar(Conexion& conexion, protocolo::TipoMensaje pedido);
  void avisar_config_de_red();
```

## Reglas
Sin comentarios. No cambies nada más (ni includes, ni otras declaraciones, ni el formato).

## Prueba
`tests/prueba_servidor_red.cpp`: «Crear una invitación se le niega*» (sirve para compilar el servidor).
