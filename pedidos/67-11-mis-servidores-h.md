# 67-11: lanzar el servidor leyendo su salida, y el firewall desde el programa (src/client/mis_servidores.h)

Devolvé `src/client/mis_servidores.h` entero. Lo que no se nombra acá queda igual, letra por letra. El .cpp de hoy tiene que seguir compilando con este .h sin cambios: no cambies la firma de `lanzar` ni saques el constructor de hoy.

## Cambios
1. Includes: agregar `<chrono>` (orden alfabético con los demás de la biblioteca estándar) y `"server/firewall.h"` (después de `"common/protocol/hostear.h"`).
2. En `ProcesoDelServidor`, públicos nuevos, en este orden: después de `lanzar`,
   `static std::optional<ProcesoDelServidor> lanzar_con_salida(const std::wstring& exe, const std::vector<std::wstring>& argumentos, gsl::span<const std::uint8_t> entrada);`
   y después de `salida()`:
   - `std::optional<protocolo::SalidaServidor> esperar(std::chrono::milliseconds plazo) const;`
   - `std::optional<std::uint8_t> leer_byte() const;`
   - `void terminar() const;`
3. La parte privada queda así:
```
 private:
  using Manija = std::unique_ptr<std::remove_pointer_t<HANDLE>, decltype(&CloseHandle)>;

  explicit ProcesoDelServidor(HANDLE proceso) : proceso_(proceso, &CloseHandle) {}
  ProcesoDelServidor(HANDLE proceso, HANDLE salida) : proceso_(proceso, &CloseHandle), salida_(salida, &CloseHandle) {}
  static std::optional<ProcesoDelServidor> abrir(const std::wstring& exe, const std::vector<std::wstring>& argumentos,
                                                 gsl::span<const std::uint8_t> entrada, const std::wstring& carpeta,
                                                 bool leer_salida);

  Manija proceso_;
  Manija salida_{nullptr, &CloseHandle};
```
4. Funciones libres nuevas, después de `bool pide_arranque(const std::wstring& carpeta);`:
```
servidor::EstadoDelFirewall firewall_del_servidor(std::uint16_t puerto, bool publicas);
std::optional<ProcesoDelServidor> pedir_firewall(std::uint16_t puerto, bool publicas);
bool puerto_libre(std::uint16_t puerto);
```

## Reglas
Sin comentarios. Solo el .h: no escribas el .cpp.

## Prueba
`tests/prueba_hostear_red.cpp`: «Lanzar el servidor: las funciones nuevas*» (solo revisa las firmas).
