#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

struct IUnknown;

#include <windows.h>
#include <objbase.h>

#include "client/descargas.h"
#include "client/guardados.h"
#include "common/archivos.h"
#include "conexion_de_archivos.h"
#include <doctest/doctest.h>

TEST_CASE("Los nombres que Windows no acepta no se guardan, los largos se acortan sin tocar la extensión y los repetidos llevan (2)") {
  const std::wstring carpeta = L"C:\\Descargas\\Ventrik";
  std::vector<std::wstring> existentes;
  const auto existe = [&existentes](const std::wstring& ruta) {
    for (const std::wstring& una : existentes) {
      if (una == ruta) {
        return true;
      }
    }
    return false;
  };
  for (const char* nombre : {"CON.txt", "nul", "com1.jpg", "LPT9.png", "foto.", "foto ", "dos  espacios.txt", "a/b.txt",
                             "a\\b.txt", "a:b.txt", "acceso.lnk", "desktop.ini", "autorun.inf", "", "con .txt"}) {
    CAPTURE(nombre);
    CHECK_FALSE(ventrik::cliente::ruta_para_guardar(carpeta, nombre, existe));
  }
  CHECK(ventrik::cliente::ruta_para_guardar(carpeta, "foto.jpg", existe) == carpeta + L"\\foto.jpg");
  existentes.push_back(carpeta + L"\\foto.jpg");
  CHECK(ventrik::cliente::ruta_para_guardar(carpeta, "foto.jpg", existe) == carpeta + L"\\foto (2).jpg");
  existentes.push_back(carpeta + L"\\foto (2).jpg.parte");
  CHECK(ventrik::cliente::ruta_para_guardar(carpeta, "foto.jpg", existe) == carpeta + L"\\foto (3).jpg");
  const auto largo = ventrik::cliente::ruta_para_guardar(carpeta, std::string(250, 'a') + ".mp4", existe);
  REQUIRE(largo);
  REQUIRE(largo->size() >= 4);
  CHECK(largo->compare(largo->size() - 4, 4, L".mp4") == 0);
  CHECK(largo->size() + 5 + 6 <= 240);
  CHECK_FALSE(ventrik::cliente::ruta_para_guardar(std::wstring(230, L'a'), "foto.jpg", existe));
}

TEST_CASE("Los programas se reconocen como peligrosos con la lista de Windows y la propia, y lo bajado lleva la marca de internet") {
  for (const wchar_t* ruta : {L"C:\\x\\juego.exe", L"C:\\x\\script.bat", L"C:\\x\\a.js", L"C:\\x\\a.scr", L"C:\\x\\a.EXE",
                              L"C:\\x\\foto.jpg.exe", L"C:\\x\\b.msi", L"C:\\x\\c.ps1"}) {
    CHECK(ventrik::cliente::es_peligroso_en_windows(ruta));
  }
  for (const wchar_t* ruta : {L"C:\\x\\foto.jpg", L"C:\\x\\notas.txt", L"C:\\x\\cancion.mp3"}) {
    CHECK_FALSE(ventrik::cliente::es_peligroso_en_windows(ruta));
  }
  const std::wstring carpeta = prueba::carpeta_temporal_nueva();
  REQUIRE(ventrik::crear_carpetas(carpeta));
  const std::wstring ruta = carpeta + L"\\bajado.txt";
  const HANDLE archivo = CreateFileW(ruta.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  REQUIRE(archivo != INVALID_HANDLE_VALUE);
  DWORD escritos = 0;
  WriteFile(archivo, "hola", 4, &escritos, nullptr);
  CloseHandle(archivo);
  DWORD banderas = 0;
  GetVolumeInformationW(carpeta.substr(0, 3).c_str(), nullptr, 0, nullptr, nullptr, &banderas, nullptr, 0);
  bool marcado = false;
  std::thread hilo([&]() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    marcado = ventrik::cliente::marcar_de_internet(ruta);
    if (SUCCEEDED(com)) {
      CoUninitialize();
    }
  });
  hilo.join();
  CHECK(marcado);
  if ((banderas & FILE_NAMED_STREAMS) != 0) {
    CHECK(GetFileAttributesW((ruta + L":Zone.Identifier").c_str()) != INVALID_FILE_ATTRIBUTES);
  }
  DeleteFileW(ruta.c_str());
  RemoveDirectoryW(carpeta.c_str());
}

TEST_CASE("La marca de internet se pone al .parte y viaja con el archivo al renombrarlo") {
  const std::wstring carpeta = prueba::carpeta_temporal_nueva();
  REQUIRE(ventrik::crear_carpetas(carpeta));
  const std::wstring parte = carpeta + L"\\foto.png.parte";
  const std::wstring destino = carpeta + L"\\foto.png";
  const HANDLE archivo = CreateFileW(parte.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  REQUIRE(archivo != INVALID_HANDLE_VALUE);
  DWORD escritos = 0;
  WriteFile(archivo, "hola", 4, &escritos, nullptr);
  CloseHandle(archivo);
  DWORD banderas = 0;
  GetVolumeInformationW(carpeta.substr(0, 3).c_str(), nullptr, 0, nullptr, nullptr, &banderas, nullptr, 0);
  bool marcado = false;
  std::thread hilo([&]() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    marcado = ventrik::cliente::marcar_de_internet(parte);
    if (SUCCEEDED(com)) {
      CoUninitialize();
    }
  });
  hilo.join();
  CHECK(marcado);
  REQUIRE(MoveFileExW(parte.c_str(), destino.c_str(), MOVEFILE_WRITE_THROUGH) != 0);
  if ((banderas & FILE_NAMED_STREAMS) != 0) {
    CHECK(GetFileAttributesW((destino + L":Zone.Identifier").c_str()) != INVALID_FILE_ATTRIBUTES);
    CHECK(GetFileAttributesW(parte.c_str()) == INVALID_FILE_ATTRIBUTES);
  }
  DeleteFileW(destino.c_str());
  RemoveDirectoryW(carpeta.c_str());
}

TEST_CASE("Solo se baja solo lo chico, analizado, de un tipo inofensivo y hasta 200 MB por día") {
  using ventrik::cliente::kTopeBajadaSolaPorDia;
  using ventrik::cliente::se_baja_solo;
  using ventrik::protocolo::EstadoArchivo;
  ventrik::protocolo::Adjunto foto;
  foto.nombre = "foto.jpg";
  foto.tamano = 2 * 1024 * 1024;
  foto.marca = static_cast<std::uint8_t>(EstadoArchivo::analizado);
  const std::uint64_t tope = 10ull * 1024 * 1024;
  CHECK(se_baja_solo(foto, tope, 0));
  CHECK_FALSE(se_baja_solo(foto, 0, 0));
  CHECK_FALSE(se_baja_solo(foto, tope, kTopeBajadaSolaPorDia - 1024 * 1024));
  CHECK(se_baja_solo(foto, tope, kTopeBajadaSolaPorDia - 2 * 1024 * 1024));
  for (const std::uint8_t marca :
       {static_cast<std::uint8_t>(EstadoArchivo::sin_analizar), static_cast<std::uint8_t>(EstadoArchivo::con_contrasena),
        static_cast<std::uint8_t>(200), static_cast<std::uint8_t>(EstadoArchivo::bloqueado)}) {
    auto copia = foto;
    copia.marca = marca;
    CHECK_FALSE(se_baja_solo(copia, tope, 0));
  }
  auto grande = foto;
  grande.tamano = 11ull * 1024 * 1024;
  CHECK_FALSE(se_baja_solo(grande, tope, 0));
  for (const char* nombre : {"juego.exe", "lib.dll", "control.cpl", "driver.sys", "x.ocx", "doc.pdf", "comprimido.zip",
                             "foto.jpg.exe", "acceso.lnk", "CON.jpg"}) {
    CAPTURE(nombre);
    auto copia = foto;
    copia.nombre = nombre;
    CHECK_FALSE(se_baja_solo(copia, tope, 0));
  }
  for (const char* nombre : {"cancion.mp3", "video.mp4", "notas.txt"}) {
    auto copia = foto;
    copia.nombre = nombre;
    CHECK(se_baja_solo(copia, tope, 0));
  }
}

TEST_CASE("Abrir un archivo no frena al que lo pide: va en otro hilo con COM de un hilo aunque el que pide tenga COM multihilo" *
          doctest::timeout(90)) {
  const HANDLE soltar = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  const HANDLE termino = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  REQUIRE(soltar != nullptr);
  REQUIRE(termino != nullptr);
  DWORD hilo_que_pide = 0;
  std::atomic<DWORD> hilo_de_la_tarea{0};
  std::atomic<long> com_de_la_tarea{E_FAIL};
  std::atomic<int> prioridad{THREAD_PRIORITY_ERROR_RETURN};
  bool empezo = false;
  DWORD tardo = 0;
  std::thread pide([&]() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    hilo_que_pide = GetCurrentThreadId();
    const DWORD antes = GetTickCount();
    empezo = ventrik::cliente::en_otro_hilo_con_com([&, soltar, termino]() {
      hilo_de_la_tarea = GetCurrentThreadId();
      prioridad = GetThreadPriority(GetCurrentThread());
      const HRESULT propio = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
      com_de_la_tarea = propio;
      if (SUCCEEDED(propio)) {
        CoUninitialize();
      }
      WaitForSingleObject(soltar, 30000);
      SetEvent(termino);
    });
    tardo = GetTickCount() - antes;
    if (SUCCEEDED(com)) {
      CoUninitialize();
    }
  });
  pide.join();
  CHECK(empezo);
  CHECK(tardo < 2000);
  CHECK(WaitForSingleObject(termino, 0) == WAIT_TIMEOUT);
  SetEvent(soltar);
  REQUIRE(WaitForSingleObject(termino, 30000) == WAIT_OBJECT_0);
  CHECK(hilo_de_la_tarea.load() != 0);
  CHECK(hilo_de_la_tarea.load() != hilo_que_pide);
  CHECK(com_de_la_tarea.load() == S_FALSE);
  CHECK(prioridad.load() == THREAD_PRIORITY_BELOW_NORMAL);
  CHECK_FALSE(ventrik::cliente::en_otro_hilo_con_com({}));
  CloseHandle(soltar);
  CloseHandle(termino);
}
