#pragma once

#include "server/anotaciones_consulta.h"

namespace ventrik::servidor {

struct EstadoDeDirectorio {
  protocolo::RelayConocido directorio;
  protocolo::EstadoEnDirectorio visible;
  protocolo::EstadoDeLista ultimo_final = protocolo::EstadoDeLista::esperando;
  Instante proxima{};
  Instante intento_en{};
  std::optional<Instante> ultima_prueba;
  bool renovacion = false;
  std::uint32_t sin_respuesta = 0;
  std::optional<protocolo::FichaAnotada> mandada;
  std::optional<red::Direccion> contactado;
  Instante contactado_en{};
  std::vector<red::Direccion> destinos;
  bool cambiada = false;
  bool quitado = false;
};

struct Toca {
  Instante cuando = Instante::max();
  TareaDeDirectorio tarea = TareaDeDirectorio::anotar;
};

Toca que_toca(const EstadoDeDirectorio& estado, const FichaArmada& ficha);
void acotar_quitados(std::vector<EstadoDeDirectorio>& estados);
bool puede_calcular(const EstadoDeDirectorio& estado, Instante ahora);
bool es_renovacion(const EstadoDeDirectorio& estado, const protocolo::FichaAnotada& ficha);
bool aplicar(EstadoDeDirectorio& estado, TareaDeDirectorio tarea, const ResultadoDeDirectorio& resultado,
             const std::optional<protocolo::FichaAnotada>& mandada, bool calculo, Instante ahora);

struct AvisoDeLista {
  protocolo::EstadoEnDirectorio estado;
  red::Direccion donde;
};

class AnotacionesEnDirectorios {
 public:
  AnotacionesEnDirectorios() = default;
  AnotacionesEnDirectorios(const AnotacionesEnDirectorios&) = delete;
  AnotacionesEnDirectorios& operator=(const AnotacionesEnDirectorios&) = delete;
  void poner(std::vector<protocolo::RelayConocido> directorios, const cifrado::IdentidadServidor& identidad,
             Instante ahora);
  void poner_ficha(FichaArmada ficha);
  void atender(Instante ahora);
  std::vector<const red::Socket*> para_leer() const;
  std::vector<const red::Socket*> para_escribir() const;
  std::vector<DirectorioActivo> activos(Instante ahora) const;
  std::vector<protocolo::EstadoEnDirectorio> estados() const;
  bool tomar_cambio();
  std::vector<AvisoDeLista> tomar_avisos();
  void cerrar();

 private:
  EstadoDeDirectorio* buscar(const cifrado::Huella::Bytes& huella);
  void empezar(EstadoDeDirectorio& estado, TareaDeDirectorio tarea, std::vector<red::Direccion> destinos,
               Instante ahora);
  void terminar(Instante ahora);
  std::unique_ptr<cifrado::ConfigTls> tls_;
  const cifrado::IdentidadServidor* identidad_ = nullptr;
  std::vector<EstadoDeDirectorio> estados_;
  FichaArmada ficha_;
  EleccionDeRelay eleccion_;
  std::optional<cifrado::Huella::Bytes> resolviendo_;
  Instante resolviendo_desde_{};
  std::optional<cifrado::Huella::Bytes> en_curso_;
  TareaDeDirectorio tarea_ = TareaDeDirectorio::anotar;
  std::optional<protocolo::FichaAnotada> mandando_;
  std::unique_ptr<ConsultaAlDirectorio> consulta_;
  bool cambio_ = false;
  std::vector<AvisoDeLista> avisos_;
};
}
