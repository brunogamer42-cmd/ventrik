
TEST_CASE("En Inicio, el boton Explorar pide abrir Explorar y Buscar en mi red sigue apagado") {
  SinVentana sin_ventana(1.0f, ImVec2(1280, 900));
  ui::PantallaInicio pantalla;
  pantalla.idioma = ventrik::elegir_idioma("es");
  const ventrik::cliente::Guardados guardados{};
  std::vector<float> explorar_en;
  std::vector<float> hostear_en;
  for (float x = 300; x < 1280; x += 6) {
    ui::Accion elegida = ui::Accion::ninguna;
    for (const bool clic : {false, true, false}) {
      ui::Pedido pedido;
      sin_ventana.cuadro([&] { pedido = ui::dibujar_inicio(pantalla, guardados); }, ImVec2(x, 129), clic);
      if (pedido.accion != ui::Accion::ninguna) {
        elegida = pedido.accion;
      }
    }
    CAPTURE(x);
    CHECK((elegida == ui::Accion::ninguna || elegida == ui::Accion::explorar || elegida == ui::Accion::hostear));
    if (elegida == ui::Accion::explorar) {
      explorar_en.push_back(x);
    } else if (elegida == ui::Accion::hostear) {
      hostear_en.push_back(x);
    }
  }
  REQUIRE_FALSE(explorar_en.empty());
  REQUIRE_FALSE(hostear_en.empty());
  CHECK(explorar_en.back() < hostear_en.front());
  CHECK(hostear_en.front() - explorar_en.back() > 60);
}
