#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <AsyncWebSocket.h>
#include <ArduinoOTA.h>  // Para actualizaciones OTA
#include <ESPmDNS.h>     // Para mDNS


// Configuración WiFi para conectarse al router
const char* ssid_router = "Smart_Padel";     // SSID de la red existente
const char* password_router = "Dsst5152+";   // Contraseña de la red existente
// *** NUEVO: Configuración OTA ***
const char* ota_hostname = "MARCADOR-PADEL";  // Nombre del dispositivo para OTA
const char* ota_password = "padel2024";       // Contraseña para OTA (CAMBIAR POR SEGURIDAD)



// CONFIGURACIÓN DE IP FIJA PARA MODO CLIENTE (STATION)
IPAddress local_IP(192, 168, 4, 203);        // IP fija deseada
IPAddress gateway(192, 168, 4, 1);           // Gateway (usualmente el router)
IPAddress subnet(255, 255, 255, 0);          // Máscara de subred
IPAddress primaryDNS(8, 8, 8, 8);            // DNS primario (Google)
IPAddress secondaryDNS(8, 8, 4, 4);          // DNS secundario (Google)

AsyncWebServer server(80);
AsyncWebSocket ws("/ws");

// Pines de botones y switch
const int buttonA = 13;          // Botón físico Izquierdo
const int buttonB = 27;          // Botón físico Derecho
const int switchLados = 14;      // Switch cambio de lados
const unsigned long debounceDelay = 50;

// Estados de botones
bool lastButtonStateA = HIGH, buttonStateA = HIGH;
bool lastButtonStateB = HIGH, buttonStateB = HIGH;
unsigned long lastDebounceTimeA = 0, lastDebounceTimeB = 0;

// Variables para detectar presión prolongada (CONTROL Z)
unsigned long buttonPressStartA = 0, buttonPressStartB = 0;
bool buttonHeldA = false, buttonHeldB = false;
bool controlZActivatedA = false, controlZActivatedB = false;
const unsigned long HOLD_TIME = 3000; // 3 segundos para Control Z

// Estados del switch de lados
bool lastSwitchState = HIGH;
bool currentSwitchState = HIGH;
bool ladosInvertidos = false;

// Nombres de jugadores individuales (máximo 15 caracteres cada uno)
String jugador1 = "JUGADOR 1";  // Equipo A
String jugador2 = "JUGADOR 2";  // Equipo A
String jugador3 = "JUGADOR 3";  // Equipo B
String jugador4 = "JUGADOR 4";  // Equipo B

// Configuración del partido
int maxSets = 3; // 1, 3 o 5 sets
bool puntoDeOro = true; // Punto de oro activado/desactivado

// Marcador principal
int puntosA = 0, puntosB = 0;
int juegosA = 0, juegosB = 0;
int setsA = 0, setsB = 0;
bool servicioA = true;

// Arrays para almacenar los resultados de cada set
int resultadosSetA[5] = {0, 0, 0, 0, 0}; // Hasta 5 sets
int resultadosSetB[5] = {0, 0, 0, 0, 0};

// Estados del partido
bool partidoTerminado = false;
bool enTiebreak = false;
bool enSuperTiebreak = false;
int puntosTiebreakA = 0, puntosTiebreakB = 0;
int contadorServicioTiebreak = 0;

// Control de tiempo de juego
unsigned long inicioPartido = 0;
unsigned long tiempoJuego = 0; // en milisegundos
bool partidoIniciado = false;

// ===== SISTEMA DE HISTORIAL MÚLTIPLE PARA CONTROL Z =====
const int MAX_HISTORIAL = 10; // Máximo 10 acciones para deshacer

struct EstadoPartido {
  int puntosA, puntosB;
  int juegosA, juegosB;
  int setsA, setsB;
  bool servicioA;
  bool enTiebreak, enSuperTiebreak;
  int puntosTiebreakA, puntosTiebreakB;
  int contadorServicioTiebreak;
  bool partidoTerminado;
  int resultadosSetA[5];
  int resultadosSetB[5];
  unsigned long tiempoJuego;
  bool partidoIniciado;
  String accion; // Descripción de la acción realizada
};

EstadoPartido historial[MAX_HISTORIAL];
int indiceHistorial = 0;  // Índice del próximo estado a guardar
int cantidadHistorial = 0; // Cantidad de estados guardados

// FUNCIÓN PARA CONECTAR A WIFI CON IP FIJA
bool conectarWiFi() {
  Serial.println("=== CONECTANDO A WIFI CON IP FIJA ===");
  Serial.println("Intentando conectar a: " + String(ssid_router));
  Serial.println("IP fija deseada: " + local_IP.toString());
  
  // Configurar modo Station
  WiFi.mode(WIFI_STA);
  
  // *** CONFIGURAR IP FIJA ANTES DE CONECTAR ***
  if (!WiFi.config(local_IP, gateway, subnet, primaryDNS, secondaryDNS)) {
    Serial.println("ERROR: No se pudo configurar IP fija");
    return false;
  }
  
  // Iniciar conexión
  WiFi.begin(ssid_router, password_router);
  
  // Esperar conexión (máximo 20 segundos)
  int intentos = 0;
  while (WiFi.status() != WL_CONNECTED && intentos < 60) {
    delay(500);
    Serial.print(".");
    intentos++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.println("WiFi conectado exitosamente con IP fija!");
    Serial.println("SSID: " + String(ssid_router));
    Serial.println("IP asignada: " + WiFi.localIP().toString());
    Serial.println("Gateway: " + WiFi.gatewayIP().toString());
    Serial.println("Máscara subred: " + WiFi.subnetMask().toString());
    Serial.println("DNS: " + WiFi.dnsIP().toString());
    Serial.println("URL: http://" + WiFi.localIP().toString());
    
    // Verificar que la IP es la que queríamos
    if (WiFi.localIP() == local_IP) {
      Serial.println("✓ IP fija configurada correctamente!");
    } else {
      Serial.println("⚠ ADVERTENCIA: IP asignada difiere de la solicitada");
    }
    
    return true;
  } else {
    Serial.println();
    Serial.println("No se pudo conectar al WiFi");
    return false;
  }
}

// Función para guardar el estado actual en el historial
void guardarEstado(String accion) {
  Serial.println("Guardando estado para acción: " + accion);
  
  // Guardar en el historial circular
  historial[indiceHistorial].puntosA = puntosA;
  historial[indiceHistorial].puntosB = puntosB;
  historial[indiceHistorial].juegosA = juegosA;
  historial[indiceHistorial].juegosB = juegosB;
  historial[indiceHistorial].setsA = setsA;
  historial[indiceHistorial].setsB = setsB;
  historial[indiceHistorial].servicioA = servicioA;
  historial[indiceHistorial].enTiebreak = enTiebreak;
  historial[indiceHistorial].enSuperTiebreak = enSuperTiebreak;
  historial[indiceHistorial].puntosTiebreakA = puntosTiebreakA;
  historial[indiceHistorial].puntosTiebreakB = puntosTiebreakB;
  historial[indiceHistorial].contadorServicioTiebreak = contadorServicioTiebreak;
  historial[indiceHistorial].partidoTerminado = partidoTerminado;
  historial[indiceHistorial].tiempoJuego = tiempoJuego;
  historial[indiceHistorial].partidoIniciado = partidoIniciado;
  historial[indiceHistorial].accion = accion;
  
  // Copiar arrays de resultados
  for (int i = 0; i < 5; i++) {
    historial[indiceHistorial].resultadosSetA[i] = resultadosSetA[i];
    historial[indiceHistorial].resultadosSetB[i] = resultadosSetB[i];
  }
  
  // Actualizar índices
  indiceHistorial = (indiceHistorial + 1) % MAX_HISTORIAL;
  if (cantidadHistorial < MAX_HISTORIAL) {
    cantidadHistorial++;
  }
  
  Serial.println("Estado guardado. Historial: " + String(cantidadHistorial) + "/" + String(MAX_HISTORIAL));
}

// Función para realizar Control Z (deshacer última acción)
void controlZ() {
  if (cantidadHistorial == 0) {
    Serial.println("No hay acciones para deshacer");
    return;
  }
  
  // Calcular el índice del último estado guardado
  int indiceAnterior = (indiceHistorial - 1 + MAX_HISTORIAL) % MAX_HISTORIAL;
  
  Serial.println("=== CONTROL Z ACTIVADO ===");
  Serial.println("Deshaciendo acción: " + historial[indiceAnterior].accion);
  
  // Restaurar el estado
  puntosA = historial[indiceAnterior].puntosA;
  puntosB = historial[indiceAnterior].puntosB;
  juegosA = historial[indiceAnterior].juegosA;
  juegosB = historial[indiceAnterior].juegosB;
  setsA = historial[indiceAnterior].setsA;
  setsB = historial[indiceAnterior].setsB;
  servicioA = historial[indiceAnterior].servicioA;
  enTiebreak = historial[indiceAnterior].enTiebreak;
  enSuperTiebreak = historial[indiceAnterior].enSuperTiebreak;
  puntosTiebreakA = historial[indiceAnterior].puntosTiebreakA;
  puntosTiebreakB = historial[indiceAnterior].puntosTiebreakB;
  contadorServicioTiebreak = historial[indiceAnterior].contadorServicioTiebreak;
  partidoTerminado = historial[indiceAnterior].partidoTerminado;
  tiempoJuego = historial[indiceAnterior].tiempoJuego;
  partidoIniciado = historial[indiceAnterior].partidoIniciado;
  
  // Restaurar arrays de resultados
  for (int i = 0; i < 5; i++) {
    resultadosSetA[i] = historial[indiceAnterior].resultadosSetA[i];
    resultadosSetB[i] = historial[indiceAnterior].resultadosSetB[i];
  }
  
  // Actualizar historial
  indiceHistorial = indiceAnterior;
  cantidadHistorial--;
  
  Serial.println("Estado restaurado:");
  Serial.println("Puntos: " + String(puntosA) + "-" + String(puntosB));
  Serial.println("Juegos: " + String(juegosA) + "-" + String(juegosB));
  Serial.println("Sets: " + String(setsA) + "-" + String(setsB));
  Serial.println("Historial restante: " + String(cantidadHistorial) + "/" + String(MAX_HISTORIAL));
  Serial.println("========================");
  
  enviarEstado();
}

// Función para limpiar el historial
void limpiarHistorial() {
  indiceHistorial = 0;
  cantidadHistorial = 0;
  Serial.println("Historial limpiado");
}

// Función para obtener texto de puntos
String obtenerPuntos(int puntos) {
  switch(puntos) {
    case 0: return "0";
    case 1: return "15";
    case 2: return "30";
    case 3: return "40";
    case 4: return "AD";
    default: return "0";
  }
}

// Función para formatear tiempo en HH:MM
String formatearTiempo(unsigned long milisegundos) {
  unsigned long segundos = milisegundos / 1000;
  unsigned long minutos = segundos / 60;
  unsigned long horas = minutos / 60;
  
  minutos = minutos % 60;
  
  String tiempo = "";
  if (horas < 10) tiempo += "0";
  tiempo += String(horas) + ":";
  if (minutos < 10) tiempo += "0";
  tiempo += String(minutos);
  
  return tiempo;
}

// Función para verificar si es match point
bool esMatchPoint(char equipo) {
  int setsNecesarios = (maxSets + 1) / 2; // Para ganar el partido
  
  if (equipo == 'A') {
    // A está a un set de ganar
    if (setsA == setsNecesarios - 1) {
      // En super tiebreak
      if (enSuperTiebreak) {
        return puntosTiebreakA >= 9 && puntosTiebreakA - puntosTiebreakB >= 1;
      }
      // En tiebreak normal
      if (enTiebreak) {
        return puntosTiebreakA >= 6 && puntosTiebreakA - puntosTiebreakB >= 1;
      }
      // En juego normal
      if (!enTiebreak && !enSuperTiebreak) {
        return (juegosA >= 5 && juegosA - juegosB >= 1 && 
               ((puntosA == 3 && puntosB < 3) || puntosA == 4));
      }
    }
  } else {
    if (setsB == setsNecesarios - 1) {
      if (enSuperTiebreak) {
        return puntosTiebreakB >= 9 && puntosTiebreakB - puntosTiebreakA >= 1;
      }
      if (enTiebreak) {
        return puntosTiebreakB >= 6 && puntosTiebreakB - puntosTiebreakA >= 1;
      }
      if (!enTiebreak && !enSuperTiebreak) {
        return (juegosB >= 5 && juegosB - juegosA >= 1 && 
               ((puntosB == 3 && puntosA < 3) || puntosB == 4));
      }
    }
  }
  return false;
}

// Función para verificar si es set point
bool esSetPoint(char equipo) {
  if (esMatchPoint(equipo)) return false; // Match point tiene prioridad
  
  if (equipo == 'A') {
    if (enSuperTiebreak) return false; // En super tiebreak no hay set points
    if (enTiebreak) {
      return puntosTiebreakA >= 6 && puntosTiebreakA - puntosTiebreakB >= 1;
    }
    if (!enTiebreak && !enSuperTiebreak) {
      return (juegosA >= 5 && juegosA - juegosB >= 1 && 
             ((puntosA == 3 && puntosB < 3) || puntosA == 4));
    }
  } else {
    if (enSuperTiebreak) return false;
    if (enTiebreak) {
      return puntosTiebreakB >= 6 && puntosTiebreakB - puntosTiebreakA >= 1;
    }
    if (!enTiebreak && !enSuperTiebreak) {
      return (juegosB >= 5 && juegosB - juegosA >= 1 && 
             ((puntosB == 3 && puntosA < 3) || puntosB == 4));
    }
  }
  return false;
}

// Función para verificar game point y break point
bool esGamePoint(char equipo) {
  if (enTiebreak || enSuperTiebreak) return false;
  if (esMatchPoint(equipo) || esSetPoint(equipo)) return false;
  
  if (equipo == 'A') {
    return ((puntosA == 3 && puntosB < 3) || puntosA == 4) && servicioA;
  } else {
    return ((puntosB == 3 && puntosA < 3) || puntosB == 4) && !servicioA;
  }
}

bool esBreakPoint(char equipo) {
  if (enTiebreak || enSuperTiebreak) return false;
  if (esMatchPoint(equipo) || esSetPoint(equipo)) return false;
  
  if (equipo == 'A') {
    return ((puntosA == 3 && puntosB < 3) || puntosA == 4) && !servicioA;
  } else {
    return ((puntosB == 3 && puntosA < 3) || puntosB == 4) && servicioA;
  }
}

// Función para verificar punto de oro
bool esPuntoDeOro() {
  return puntoDeOro && !enTiebreak && !enSuperTiebreak && 
         puntosA == 3 && puntosB == 3;
}

// Función para obtener estado del juego CON NOMBRES DE JUGADORES
String obtenerEstado() {
  if (partidoTerminado) return "TERMINADO";
  
  if (enSuperTiebreak) return "SUPER TIEBREAK";
  if (enTiebreak) return "TIEBREAK";
  
  // Verificar match points
  if (esMatchPoint('A')) {
    return "MATCH POINT EQ. A";
  }
  if (esMatchPoint('B')) {
    return "MATCH POINT EQ. B";
  }
  
  // Verificar set points
  if (esSetPoint('A')) {
    return "SET POINT EQ. A";
  }
  if (esSetPoint('B')) {
    return "SET POINT EQ. B";
  }
  
  // Verificar punto de oro
  if (esPuntoDeOro()) {
    return "PUNTO DE ORO";
  }
  
  // Verificar deuce normal
  if (puntosA == 3 && puntosB == 3 && !puntoDeOro) {
    return "DEUCE";
  }
  
  // Verificar game points y break points
  if (esGamePoint('A')) {
    return "GAME POINT EQ. A";
  }
  if (esGamePoint('B')) {
    return "GAME POINT EQ. B";
  }
  if (esBreakPoint('A')) {
    return "BREAK POINT EQ. A";
  }
  if (esBreakPoint('B')) {
    return "BREAK POINT EQ. B";
  }
  
  return "EN JUEGO";
}

// Función para enviar estado - incluye información del historial
void enviarEstado() {
  // Actualizar tiempo de juego
  if (partidoIniciado && !partidoTerminado) {
    tiempoJuego = millis() - inicioPartido;
  }
  
  String mensaje = "";
  
  // Formato: PUNTOS_A,PUNTOS_B,JUEGOS_A,JUEGOS_B,SETS_A,SETS_B,SERVICIO,ESTADO,MAX_SETS,PUNTO_ORO,SET_RESULTS,TIEMPO_JUEGO,LADOS_INVERTIDOS,J1,J2,J3,J4,CANTIDAD_HISTORIAL,HORA_ACTUAL
  if (enTiebreak || enSuperTiebreak) {
    mensaje = String(puntosTiebreakA) + "," + String(puntosTiebreakB);
  } else {
    mensaje = obtenerPuntos(puntosA) + "," + obtenerPuntos(puntosB);
  }
  
  mensaje += "," + String(juegosA) + "," + String(juegosB);
  mensaje += "," + String(setsA) + "," + String(setsB);
  mensaje += "," + String(servicioA ? "A" : "B");
  mensaje += "," + obtenerEstado();
  mensaje += "," + String(maxSets);
  mensaje += "," + String(puntoDeOro ? "1" : "0");
  
  // Agregar resultados de cada set
  mensaje += ",";
  for (int i = 0; i < maxSets; i++) {
    if (i > 0) mensaje += "-";
    
    // Para el set actual en progreso, usar juegos actuales
    if (i == setsA + setsB) {
      mensaje += String(juegosA) + ":" + String(juegosB);
    } else {
      // Para sets completados o futuros, usar los resultados guardados
      mensaje += String(resultadosSetA[i]) + ":" + String(resultadosSetB[i]);
    }
  }
  
  // Agregar tiempo de juego
  mensaje += "," + formatearTiempo(tiempoJuego);
  
  // Agregar estado de lados
  mensaje += "," + String(ladosInvertidos ? "1" : "0");
  
  // Agregar nombres de los 4 jugadores
  mensaje += "," + jugador1;
  mensaje += "," + jugador2;
  mensaje += "," + jugador3;
  mensaje += "," + jugador4;
  
  // Agregar cantidad de acciones que se pueden deshacer
  mensaje += "," + String(cantidadHistorial);
  
  // Agregar hora actual (formato simple HH:MM)
  mensaje += ",00:00";  // Placeholder vacío
  // Validación del mensaje
  if (mensaje.length() < 20) {
    Serial.println("ERROR: Mensaje muy corto, no enviando");
    Serial.println("Longitud: " + String(mensaje.length()));
    return;
  }
  
  int comas = 0;
  for (int i = 0; i < mensaje.length(); i++) {
    if (mensaje.charAt(i) == ',') comas++;
  }
  if (comas < 18) {
    Serial.println("ERROR: Formato incorrecto, comas encontradas: " + String(comas) + " (necesarias: 18)");
    Serial.println("Mensaje problemático: " + mensaje);
    return;
  }
  
  Serial.println("=== ESTADO ACTUAL ===");
  Serial.println("Equipo A: " + jugador1 + " / " + jugador2);
  Serial.println("Equipo B: " + jugador3 + " / " + jugador4);
  Serial.println("Puntos A: " + String(puntosA) + " (" + obtenerPuntos(puntosA) + ")");
  Serial.println("Puntos B: " + String(puntosB) + " (" + obtenerPuntos(puntosB) + ")");
  Serial.println("Juegos: " + String(juegosA) + "-" + String(juegosB));
  Serial.println("Sets: " + String(setsA) + "-" + String(setsB));
  Serial.println("Tiempo: " + formatearTiempo(tiempoJuego));
  
  // MEJORADO: Mostrar claramente el estado de los lados
  if (ladosInvertidos) {
    Serial.println("Lados: INVERTIDOS (B <> A) - Equipo B izquierda, Equipo A derecha");
  } else {
    Serial.println("Lados: NORMALES (A <> B) - Equipo A izquierda, Equipo B derecha");
  }
  
  Serial.println("Historial: " + String(cantidadHistorial) + "/" + String(MAX_HISTORIAL));
  Serial.println("Clientes WebSocket conectados: " + String(ws.count()));
  Serial.println("Comas en mensaje: " + String(comas));
  Serial.println("Mensaje WebSocket enviado: " + mensaje);
  Serial.println("====================");
  
  // Enviar a todos los clientes conectados
  if (ws.count() > 0) {
    ws.textAll(mensaje);
    Serial.println("✓ Mensaje enviado a " + String(ws.count()) + " cliente(s)");
  } else {
    Serial.println("⚠ No hay clientes WebSocket conectados");
  }
}

// Función corregida - Ahora el tiebreak siempre muestra 7-6
void setGanado(char equipo) {
  // Guardar estado antes de cambiar
  String accion = "SET GANADO " + String(equipo);
  guardarEstado(accion);
  
  // Guardar el resultado del set antes de resetear
  int setActual = setsA + setsB; // Índice del set que acaba de terminar
  if (setActual < 5) { // Máximo 5 sets
    if (enTiebreak || enSuperTiebreak) {
      // En tiebreak, el resultado siempre es 7-6 para el ganador
      if (equipo == 'A') {
        resultadosSetA[setActual] = 7;
        resultadosSetB[setActual] = 6;
      } else {
        resultadosSetA[setActual] = 6;
        resultadosSetB[setActual] = 7;
      }
    } else {
      // Juego normal, guardar los juegos actuales
      resultadosSetA[setActual] = juegosA;
      resultadosSetB[setActual] = juegosB;
    }
  }
  
  if (equipo == 'A') setsA++;
  else setsB++;
  
  // Reset del set
  puntosA = puntosB = juegosA = juegosB = 0;
  puntosTiebreakA = puntosTiebreakB = contadorServicioTiebreak = 0;
  enTiebreak = enSuperTiebreak = false;
  
  int setsNecesarios = (maxSets + 1) / 2;
  
  if (setsA == setsNecesarios) {
    partidoTerminado = true;
    Serial.println("PARTIDO TERMINADO - GANADORES: " + jugador1 + " / " + jugador2);
  } else if (setsB == setsNecesarios) {
    partidoTerminado = true;
    Serial.println("PARTIDO TERMINADO - GANADORES: " + jugador3 + " / " + jugador4);
  }
  
  enviarEstado();
}

void revisarSet() {
  // Determinar si necesitamos super tiebreak
  bool necesitaSuperTiebreak = false;
  if (maxSets == 3 && setsA == 1 && setsB == 1) necesitaSuperTiebreak = true;
  if (maxSets == 5 && setsA == 2 && setsB == 2) necesitaSuperTiebreak = true;
  
  // Tiebreak al 6-6
  if (juegosA == 6 && juegosB == 6 && !enTiebreak) {
    // Guardar estado antes del tiebreak
    String accion = necesitaSuperTiebreak ? "SUPER TIEBREAK" : "TIEBREAK";
    guardarEstado(accion);
    
    if (necesitaSuperTiebreak) {
      enSuperTiebreak = true;
      Serial.println("SUPER TIEBREAK iniciado");
    } else {
      enTiebreak = true;
      Serial.println("TIEBREAK iniciado");
    }
    puntosTiebreakA = puntosTiebreakB = contadorServicioTiebreak = 0;
    
    Serial.println("Tiebreak - Servicio inicial: " + String(servicioA ? "A" : "B"));
    
    enviarEstado();
    return;
  }
  
  // Set ganado por diferencia de 2 juegos
  if (juegosA >= 6 && juegosA - juegosB >= 2) {
    setGanado('A');
  } else if (juegosB >= 6 && juegosB - juegosA >= 2) {
    setGanado('B');
  }
}

void juegoGanado(char equipo) {
  // Guardar estado antes de cambiar
  String accion = "JUEGO GANADO " + String(equipo);
  guardarEstado(accion);
  
  puntosA = puntosB = 0;
  if (equipo == 'A') juegosA++;
  else juegosB++;
  
  servicioA = !servicioA;
  
  Serial.println("Juego ganado por " + String(equipo) + " - Juegos: " + String(juegosA) + "-" + String(juegosB));
  
  revisarSet();
  
  if (!partidoTerminado) {
    enviarEstado();
  }
}

void puntoPara(char equipo) {
  if (partidoTerminado) return;
  
  // Guardar estado antes de hacer cambios
  String accion = "PUNTO " + String(equipo);
  guardarEstado(accion);
  
  // Inicializar contador de tiempo si es el primer punto
  if (!partidoIniciado) {
    inicioPartido = millis();
    partidoIniciado = true;
    Serial.println("PARTIDO INICIADO - Cronómetro activado");
  }
  
  Serial.println("Punto para " + String(equipo));
  
  // Tiebreak y Super Tiebreak
  if (enTiebreak || enSuperTiebreak) {
    if (equipo == 'A') puntosTiebreakA++;
    else puntosTiebreakB++;
    
    contadorServicioTiebreak++;
    
    if (contadorServicioTiebreak == 1) {
      servicioA = !servicioA;
      Serial.println("Tiebreak - Punto 1 completado, cambia servicio a: " + String(servicioA ? "A" : "B"));
    } else if (contadorServicioTiebreak > 1) {
      if ((contadorServicioTiebreak - 1) % 2 == 0) {
        servicioA = !servicioA;
        Serial.println("Tiebreak - Punto " + String(contadorServicioTiebreak) + ", cambia servicio a: " + String(servicioA ? "A" : "B"));
      }
    }
    
    Serial.println("Tiebreak: " + String(puntosTiebreakA) + "-" + String(puntosTiebreakB) + 
                   " (Punto " + String(contadorServicioTiebreak) + 
                   ", Sirve: " + String(servicioA ? "A" : "B") + ")");
    
    int limite = enSuperTiebreak ? 10 : 7;
    if ((puntosTiebreakA >= limite || puntosTiebreakB >= limite) && 
        abs(puntosTiebreakA - puntosTiebreakB) >= 2) {
      setGanado(puntosTiebreakA > puntosTiebreakB ? 'A' : 'B');
    } else {
      enviarEstado();
    }
    return;
  }
  
  // Juego normal
  if (equipo == 'A') {
    if (puntosA < 3) {
      puntosA++;
      Serial.println("Punto A incrementado a: " + String(puntosA));
      enviarEstado();
    } else if (puntosA == 3 && puntosB < 3) {
      juegoGanado('A');
      return;
    } else if (puntosA == 3 && puntosB == 3) {
      if (puntoDeOro) {
        juegoGanado('A');
        return;
      } else {
        puntosA = 4;
        Serial.println("Ventaja A");
        enviarEstado();
      }
    } else if (puntosA == 4) {
      juegoGanado('A');
      return;
    } else if (puntosB == 4) {
      puntosA = puntosB = 3;
      Serial.println("Volver a deuce");
      enviarEstado();
    }
  } else {
    if (puntosB < 3) {
      puntosB++;
      Serial.println("Punto B incrementado a: " + String(puntosB));
      enviarEstado();
    } else if (puntosB == 3 && puntosA < 3) {
      juegoGanado('B');
      return;
    } else if (puntosB == 3 && puntosA == 3) {
      if (puntoDeOro) {
        juegoGanado('B');
        return;
      } else {
        puntosB = 4;
        Serial.println("Ventaja B");
        enviarEstado();
      }
    } else if (puntosB == 4) {
      juegoGanado('B');
      return;
    } else if (puntosA == 4) {
      puntosA = puntosB = 3;
      Serial.println("Volver a deuce");
      enviarEstado();
    }
  }
}

// Función para cambiar configuración
void cambiarConfiguracion(String config, String valor) {
  if (config == "sets") {
    int newSets = valor.toInt();
    if (newSets == 1 || newSets == 3 || newSets == 5) {
      maxSets = newSets;
      Serial.println("Configuracion cambiada: " + String(maxSets) + " sets");
    }
  } else if (config == "oro") {
    puntoDeOro = (valor == "1");
    Serial.println("Punto de oro: " + String(puntoDeOro ? "activado" : "desactivado"));
  } else if (config == "jugador1") {
    if (valor.length() > 0 && valor.length() <= 15) {
      valor.toUpperCase();
      jugador1 = valor;
      Serial.println("Jugador 1 cambiado a: " + jugador1);
    }
  } else if (config == "jugador2") {
    if (valor.length() > 0 && valor.length() <= 15) {
      valor.toUpperCase();
      jugador2 = valor;
      Serial.println("Jugador 2 cambiado a: " + jugador2);
    }
  } else if (config == "jugador3") {
    if (valor.length() > 0 && valor.length() <= 15) {
      valor.toUpperCase();
      jugador3 = valor;
      Serial.println("Jugador 3 cambiado a: " + jugador3);
    }
  } else if (config == "jugador4") {
    if (valor.length() > 0 && valor.length() <= 15) {
      valor.toUpperCase();
      jugador4 = valor;
      Serial.println("Jugador 4 cambiado a: " + jugador4);
    }
  }
  enviarEstado();
}

void reiniciarPartido() {
  Serial.println("Reiniciando partido...");
  
  puntosA = puntosB = juegosA = juegosB = setsA = setsB = 0;
  puntosTiebreakA = puntosTiebreakB = contadorServicioTiebreak = 0;
  partidoTerminado = enTiebreak = enSuperTiebreak = false;
  servicioA = true;
  
  // Resetear tiempo
  partidoIniciado = false;
  inicioPartido = 0;
  tiempoJuego = 0;
  
  // Resetear resultados de sets
  for (int i = 0; i < 5; i++) {
    resultadosSetA[i] = 0;
    resultadosSetB[i] = 0;
  }
  
  // Limpiar historial
  limpiarHistorial();
  
  enviarEstado();
}

// Evento WebSocket
void onWsEvent(AsyncWebSocket *server, AsyncWebSocketClient *client,
               AwsEventType type, void *arg, uint8_t *data, size_t len) {
  if (type == WS_EVT_CONNECT) {
    Serial.println("Cliente WebSocket conectado - IP: " + client->remoteIP().toString());
    enviarEstado();
  }
  
  if (type == WS_EVT_DISCONNECT) {
    Serial.println("Cliente WebSocket desconectado");
  }
  
  if (type == WS_EVT_DATA) {
    String mensaje = "";
    for (size_t i = 0; i < len; i++) {
      mensaje += (char)data[i];
    }
    
    Serial.println("Mensaje recibido: " + mensaje);
    
    if (mensaje == "puntoA") {
      puntoPara('A');
    } else if (mensaje == "puntoB") {
      puntoPara('B');
    } else if (mensaje == "controlz") {
      // Control Z desde la web
      controlZ();
    } else if (mensaje == "reset") {
      reiniciarPartido();
    } else if (mensaje.startsWith("config:")) {
      int firstColon = mensaje.indexOf(':', 7);
      if (firstColon > 0) {
        String config = mensaje.substring(7, firstColon);
        String valor = mensaje.substring(firstColon + 1);
        cambiarConfiguracion(config, valor);
      }
    } else if (mensaje == "ping") {
      client->text("pong");
    }
  }
}

// *** NUEVO: Función para configurar OTA ***
void configurarOTA() {
  Serial.println("=== CONFIGURANDO OTA ===");
  
  // Configurar hostname
  ArduinoOTA.setHostname(ota_hostname);
  
  // Configurar contraseña (IMPORTANTE: cambiar por una segura)
  ArduinoOTA.setPassword(ota_password);
  
  // Configurar puerto (por defecto 3232)
  ArduinoOTA.setPort(3232);
  
  // Configurar callbacks para eventos OTA
  ArduinoOTA.onStart([]() {
    String type;
    if (ArduinoOTA.getCommand() == U_FLASH) {
      type = "sketch";
    } else { // U_SPIFFS
      type = "filesystem";
    }
    
    // IMPORTANTE: Detener todas las operaciones críticas
    ws.textAll("OTA_UPDATE_START");
    Serial.println("Iniciando actualización OTA: " + type);
  });
  
  ArduinoOTA.onEnd([]() {
    Serial.println("\nActualización OTA completada");
    ws.textAll("OTA_UPDATE_COMPLETE");
  });
  
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    unsigned int percentage = (progress / (total / 100));
    Serial.printf("Progreso OTA: %u%%\r", percentage);
    
    // Enviar progreso a los clientes web cada 10%
    static unsigned int lastPercentage = 0;
    if (percentage != lastPercentage && percentage % 10 == 0) {
      ws.textAll("OTA_PROGRESS:" + String(percentage));
      lastPercentage = percentage;
    }
  });
  
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("Error OTA[%u]: ", error);
    if (error == OTA_AUTH_ERROR) {
      Serial.println("Error de autenticación");
      ws.textAll("OTA_ERROR:AUTH");
    } else if (error == OTA_BEGIN_ERROR) {
      Serial.println("Error al iniciar");
      ws.textAll("OTA_ERROR:BEGIN");
    } else if (error == OTA_CONNECT_ERROR) {
      Serial.println("Error de conexión");
      ws.textAll("OTA_ERROR:CONNECT");
    } else if (error == OTA_RECEIVE_ERROR) {
      Serial.println("Error al recibir");
      ws.textAll("OTA_ERROR:RECEIVE");
    } else if (error == OTA_END_ERROR) {
      Serial.println("Error al finalizar");
      ws.textAll("OTA_ERROR:END");
    }
  });
  
  // Iniciar servicio OTA
  ArduinoOTA.begin();
  
  Serial.println("OTA configurado exitosamente");
  Serial.println("Hostname: " + String(ota_hostname));
  Serial.println("Puerto OTA: 3232");
  Serial.println("========================");
}

// *** NUEVO: Función para configurar mDNS (opcional pero útil) ***
void configurarMDNS() {
  if (MDNS.begin(ota_hostname)) {
    Serial.println("mDNS iniciado: http://" + String(ota_hostname) + ".local");
    
    // Agregar servicios
    MDNS.addService("http", "tcp", 80);
    MDNS.addService("ws", "tcp", 80);
    MDNS.addService("arduino", "tcp", 3232); // Para OTA
    
    Serial.println("Servicios mDNS agregados");
  } else {
    Serial.println("Error iniciando mDNS");
  }
}


void setup() {
  Serial.begin(9600);
  delay(2000);
  
  Serial.println("=== MARCADOR PADEL CON IP FIJA ===");
  Serial.println("Iniciando sistema...");
  Serial.println("IP fija configurada: 192.168.4.203");
  
  // Configurar pines de botones y switch
  pinMode(buttonA, INPUT_PULLUP);
  pinMode(buttonB, INPUT_PULLUP);
  pinMode(switchLados, INPUT_PULLUP);
  
// CONECTAR A LA RED WIFI CON IP FIJA (OBLIGATORIO)
Serial.println("Conectando a WiFi - MODO SOLO ROUTER");
bool wifiConectado = conectarWiFi();

if (!wifiConectado) {
  Serial.println("ERROR CRÍTICO: No se pudo conectar al router");
  Serial.println("Verificar:");
  Serial.println("- SSID: " + String(ssid_router));
  Serial.println("- Contraseña del WiFi");
  Serial.println("- Router encendido");
  Serial.println("REINICIANDO EN 10 SEGUNDOS...");
  delay(10000);
  ESP.restart(); // Reiniciar ESP32
}
  
  // Mostrar información de configuración
  String tipoConexion = WiFi.getMode() == WIFI_STA ? "Cliente WiFi" : "Access Point";
  String ip = WiFi.getMode() == WIFI_STA ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
  String red = String(ssid_router);
  
  Serial.println("======================");
  Serial.println("Modo: " + tipoConexion);
  Serial.println("Red: " + red);
  Serial.println("OTA HABILITADO:");
  Serial.println("- Hostname: " + String(ota_hostname));
  Serial.println("- mDNS: http://" + String(ota_hostname) + ".local");
  Serial.println("- Puerto OTA: 3232");
  Serial.println("- Password OTA: " + String(ota_password));
  Serial.println("IP FIJA: " + ip);
  Serial.println("URL: http://" + ip);
  
  // Verificar que efectivamente tenemos la IP que queríamos
  if (ip == "192.168.4.203") {
    Serial.println("✓ IP FIJA CONFIRMADA: 192.168.4.203");
  } else {
    Serial.println("⚠ ADVERTENCIA: IP diferente a la esperada");
  }
  // Configurar OTA después de conectar WiFi
Serial.println("Configurando OTA...");
configurarOTA();
configurarMDNS();

  Serial.println("Configuracion inicial:");
  Serial.println("- Sets: " + String(maxSets));
  Serial.println("- Punto de oro: " + String(puntoDeOro ? "activado" : "desactivado"));
  Serial.println("- Equipo A: " + jugador1 + " / " + jugador2);
  Serial.println("- Equipo B: " + jugador3 + " / " + jugador4);
  Serial.println("- Switch lados: Pin " + String(switchLados));
  Serial.println("- HIGH = Normal (A <> B) - Equipo A izquierda, Equipo B derecha");
  Serial.println("- LOW = Invertido (B <> A) - Equipo B izquierda, Equipo A derecha");
  Serial.println("BOTONES:");
  Serial.println("- Presion corta: SUMAR punto");
  Serial.println("- Mantener 3+ segundos: CONTROL Z");
  Serial.println("- Historial: " + String(MAX_HISTORIAL) + " acciones");
  Serial.println("- CONTROL Z disponible desde:");
  Serial.println("  * Botón físico A (3+ segundos)");
  Serial.println("  * Botón físico B (3+ segundos)");
  Serial.println("  * Botón web (click)");
  Serial.println("======================");
  
  // Configurar WebSocket
  ws.onEvent(onWsEvent);
  server.addHandler(&ws);
  
  // Página web CON LETRAS GIGANTES
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    String html = R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
  <meta charset="utf-8" />
  <title>URBANO SPORTCENTER</title>
  <meta name="viewport" content="width=device-width, initial-scale=1" />
  <style>
    :root {
      --brand: #ff8c00;
      --brand-700: #e67e00;
      --bg: #f5f5f5;
      --text: #333;
      --card: #fff;
      --muted: #ddd;
      --shadow: 0 4px 12px rgba(0,0,0,.1);
    }

    @media (prefers-color-scheme: dark) {
      :root {
        --bg: #111;
        --card: #1a1a1a;
        --text: #eee;
        --muted: #444;
        --shadow: 0 6px 20px rgba(0,0,0,.4);
      }
    }

    * { box-sizing: border-box; }
    html, body { height: 100%; }
    body { 
      font-family: system-ui, -apple-system, Segoe UI, Roboto, Arial, sans-serif; 
      margin: 0; 
      padding: 20px; 
      background: var(--bg);
      color: var(--text);
      font-size: 18px;
      line-height: 1.35;
    }
    .container { max-width: 1200px; margin: 0 auto; }

    /* MARCADOR */
    .scoreboard {
      background: var(--card);
      border-radius: 12px;
      box-shadow: var(--shadow);
      overflow: hidden;
      margin-bottom: 24px;
    }

    .scoreboard-header {
      background: #333;
      color: white;
      padding: 12px 16px;
      font-size: clamp(18px, 2.2vw, 24px);
      font-weight: 800;
      display: grid;
      grid-template-columns: 300px 1fr;
      gap: 12px;
      text-align: center;
    }

    .sets-header {
      display: grid;
      grid-template-columns: repeat(3, 1fr);
      gap: 12px;
    }

    .team-row {
      padding: 16px;
      border-bottom: 2px solid var(--bg);
      display: grid;
      grid-template-columns: 300px 1fr;
      gap: 12px;
      align-items: center;
    }
    .team-row:last-child { border-bottom: none; }

    .team-info {
      display: flex;
      align-items: center;
      gap: 12px;
      font-size: 24px;
      font-weight: 800;
      color: var(--text);
      min-width: 0;
    }

    .team-names { display: flex; flex-direction: column; min-width: 0; }

    .player-name {
      font-size: clamp(18px, 3vw, 32px);
      margin: 2px 0;
      white-space: nowrap;
      overflow: hidden;
      text-overflow: ellipsis;
      max-width: 100%;
      letter-spacing: .3px;
    }

    .serve-indicator {
      width: 20px; height: 20px; border-radius: 50%; flex-shrink: 0;
      border: 2px solid var(--muted);
    }
    .serve-indicator.active { background: var(--brand); border-color: var(--brand); }
    .serve-indicator.inactive { background: #bdbdbd; }

    .sets-scores {
      display: grid;
      grid-template-columns: repeat(3, 1fr);
      gap: 12px;
      text-align: center;
    }

    .set-score {
      font-size: clamp(28px, 7vw, 80px);
      font-weight: 800;
      padding: 12px;
      border-radius: 10px;
      background: var(--bg);
      color: var(--text);
      border: 3px solid var(--muted);
    }
    .set-score.won {
      background: #fff4e6;
      color: var(--brand);
      border-color: var(--brand);
    }
    .set-score.playing {
      background: #fff4e6;
      color: #ff4500;
      border-color: var(--brand);
    }

    /* PUNTOS PRINCIPALES */
    .giant-points {
      display: flex;
      justify-content: center;
      gap: 24px;
      margin: 10px 0 20px 0;
      flex-wrap: wrap;
    }

    .point-box {
      background: var(--brand);
      color: white;
      font-size: clamp(48px, 12vw, 160px);
      font-weight: 900;
      padding: 18px 32px;
      border-radius: 15px;
      text-align: center;
      box-shadow: var(--shadow);
      width: 200px;
      height: 160px;
      display: flex;
      align-items: center;
      justify-content: center;
    }

    /* BARRA DE CONTROLES CON DIMENSIONES FIJAS */
    .controls-bar {
      display: flex;
      align-items: center;
      justify-content: center;
      gap: 12px;
      background: var(--card);
      padding: 12px 16px;
      border-radius: 12px;
      box-shadow: var(--shadow);
      margin: 20px 0;
      min-height: 70px; /* ALTURA FIJA */
    }

    /* ELEMENTO BASE COMÚN PARA TODOS LOS CONTROLES */
    .control-element {
      height: 60px; /* ALTURA FIJA para todos */
      display: flex;
      align-items: center;
      justify-content: center;
      font-weight: 800;
      border-radius: 10px;
      border: none;
      cursor: pointer;
      transition: all 0.2s ease;
      font-size: 18px;
      white-space: nowrap;
      box-sizing: border-box;
    }

    /* ESTADO DE CONEXIÓN */
    .connection-status {
      width: 140px; /* ANCHO FIJO */
      background: var(--card);
      color: var(--brand);
      border: 3px solid var(--brand);
      font-size: 16px;
    }

    /* TIEMPO DE JUEGO */
    .game-time {
      width: 120px; /* ANCHO FIJO */
      background: #fff7ef;
      color: var(--text);
      border: 3px solid var(--brand);
      font-size: 24px;
      font-weight: 900;
    }

    /* ESTADO DEL PARTIDO */
    .game-status {
      min-width: 220px; /* ANCHO MÍNIMO */
      max-width: 320px; /* ANCHO MÁXIMO */
      width: auto;
      padding: 0 16px;
      background: #4b5563;
      color: #fff;
      font-size: 16px;
      text-align: center;
      overflow: hidden;
      text-overflow: ellipsis;
    }

    /* Estados específicos */
    .game-status.alert {
      background: var(--brand);
      animation: pulse 1.5s infinite;
    }

    .game-status.match-point {
      background: #dc2626;
      animation: pulse 1.5s infinite;
    }

    @keyframes pulse {
      0%, 100% { opacity: 1; }
      50% { opacity: 0.8; }
    }

    /* BOTONES DE PUNTOS */
    .btn-point {
      width: 80px; /* ANCHO FIJO */
      background: linear-gradient(135deg, var(--brand), #ff4500);
      color: #fff;
      font-size: 20px;
      font-weight: 900;
    }

    .btn-point:hover {
      background: linear-gradient(135deg, var(--brand-700), #e03e00);
      transform: translateY(-2px);
    }

    /* BOTÓN DESHACER */
    .btn-undo {
      width: 130px; /* ANCHO FIJO */
      background: #6b7280;
      color: #fff;
      font-size: 16px;
      position: relative;
    }

    .btn-undo:not(.disabled):hover {
      background: #4b5563;
      transform: translateY(-2px);
    }

    .btn-undo.disabled {
      background: #d1d5db;
      color: #9ca3af;
      cursor: not-allowed;
    }

    .btn-undo:disabled {
      background: #d1d5db;
      color: #9ca3af;
      cursor: not-allowed;
    }

    /* CONTADOR DEL HISTORIAL */
    .history-badge {
      position: absolute;
      top: -8px;
      right: -8px;
      background: #dc2626;
      color: #fff;
      border-radius: 50%;
      width: 24px;
      height: 24px;
      font-size: 12px;
      font-weight: 700;
      display: flex;
      align-items: center;
      justify-content: center;
      border: 2px solid #fff;
    }

    /* BOTÓN REINICIAR */
    .btn-reset {
      width: 130px; /* ANCHO FIJO */
      background: #ef4444;
      color: #fff;
      font-size: 16px;
    }

    .btn-reset:hover {
      background: #dc2626;
      transform: translateY(-2px);
    }

    /* CONFIGURACIÃ"N */
    .config-section { margin-top: 30px; padding-top: 20px; border-top: 3px solid var(--brand); }
    .config-panel { background: var(--card); padding: 20px; border-radius: 12px; box-shadow: var(--shadow); }
    .config-title { font-size: clamp(20px, 3vw, 28px); font-weight: 900; color: var(--text); margin-bottom: 20px; text-align: center; }
    .name-input-row, .config-row { display: flex; justify-content: space-between; align-items: center; gap: 12px; margin-bottom: 16px; padding: 12px 0; border-bottom: 2px solid var(--bg); flex-wrap: wrap; }
    .config-label { font-size: 18px; font-weight: 800; color: var(--text); }
    .name-input-group { display: flex; gap: 8px; align-items: center; flex-wrap: wrap; }
    .name-input { padding: 10px 12px; border: 2px solid var(--brand); border-radius: 6px; font-size: 16px; width: min(240px, 48vw); }
    .btn-name, .btn-config { padding: 10px 16px; border: 2px solid var(--brand); background: var(--card); color: var(--brand); border-radius: 8px; cursor: pointer; font-weight: 800; }
    .btn-name:hover, .btn-config:hover { background: var(--brand); color: white; }
    .btn-config.active { background: var(--brand); color: white; }
    .config-buttons { display: flex; gap: 8px; flex-wrap: wrap; }

    /* Responsivo */
    @media (max-width: 768px) {
      .controls-bar {
        gap: 8px;
        padding: 8px 12px;
        min-height: 60px;
      }

      .control-element {
        height: 50px;
        font-size: 16px;
      }

      .connection-status {
        width: 110px;
        font-size: 14px;
      }

      .game-time {
        width: 90px;
        font-size: 18px;
      }

      .game-status {
        min-width: 160px;
        max-width: 220px;
        font-size: 14px;
      }

      .btn-point {
        width: 60px;
        font-size: 18px;
      }

      .btn-undo, .btn-reset {
        width: 100px;
        font-size: 14px;
      }

      .scoreboard-header,
      .team-row { grid-template-columns: 1fr; }
      .team-info { justify-content: center; }
      .sets-scores { gap: 8px; }
    }

    @media (max-width: 480px) {
      .controls-bar {
        flex-wrap: wrap;
        gap: 6px;
        justify-content: center;
      }

      .control-element {
        height: 44px;
        font-size: 14px;
      }
    }
  </style>
</head>
<body>
  <div class="container">
    <!-- PUNTOS GIGANTES ARRIBA -->
    <div class="giant-points" aria-label="Puntos actuales">
      <div class="point-box" id="scoreA" role="status" aria-live="polite">0</div>
      <div class="point-box" id="scoreB" role="status" aria-live="polite">0</div>
    </div>

    <!-- MARCADOR PRINCIPAL -->
    <div class="scoreboard" aria-label="Marcador de sets">
      <div class="scoreboard-header">
        <div>JUGADORES</div>
        <div class="sets-header" id="setsHeader">
          <div>SET 1</div>
          <div>SET 2</div>
          <div>SET 3</div>
        </div>
      </div>

      <!-- EQUIPO A -->
      <div class="team-row">
        <div class="team-info">
          <span class="serve-indicator active" id="serveA" aria-label="Saca equipo A"></span>
          <div class="team-names">
            <div class="player-name" id="player1">JUGADOR 1</div>
            <div class="player-name" id="player2">JUGADOR 2</div>
          </div>
        </div>
        <div class="sets-scores" aria-label="Sets equipo A">
          <div class="set-score" id="setA1">0</div>
          <div class="set-score" id="setA2">0</div>
          <div class="set-score" id="setA3">0</div>
          <div class="set-score" id="setA4" style="display:none;">0</div>
          <div class="set-score" id="setA5" style="display:none;">0</div>
        </div>
      </div>

      <!-- EQUIPO B -->
      <div class="team-row">
        <div class="team-info">
          <span class="serve-indicator inactive" id="serveB" aria-label="Saca equipo B"></span>
          <div class="team-names">
            <div class="player-name" id="player3">JUGADOR 3</div>
            <div class="player-name" id="player4">JUGADOR 4</div>
          </div>
        </div>
        <div class="sets-scores" aria-label="Sets equipo B">
          <div class="set-score" id="setB1">0</div>
          <div class="set-score" id="setB2">0</div>
          <div class="set-score" id="setB3">0</div>
          <div class="set-score" id="setB4" style="display:none;">0</div>
          <div class="set-score" id="setB5" style="display:none;">0</div>
        </div>
      </div>
    </div>

    <!-- BARRA DE CONTROLES CON DIMENSIONES FIJAS -->
    <div class="controls-bar">
      <div class="control-element connection-status" id="connectionStatus" role="status" aria-live="polite">Conectado</div>
      <div class="control-element game-time" id="gameTime" role="status" aria-live="polite" aria-label="Tiempo de juego">00:00</div>
      <div class="control-element game-status" id="gameStatus" role="status" aria-live="polite">EN JUEGO</div>
      <button class="control-element btn-point" id="btnA" onclick="puntoA()" aria-label="Sumar punto A">+A</button>
      <button class="control-element btn-point" id="btnB" onclick="puntoB()" aria-label="Sumar punto B">+B</button>
      <button class="control-element btn-undo" id="controlzBtn" onclick="controlZ()" disabled aria-label="Deshacer último">
        DESHACER
        <span class="history-badge" id="historyCounter" style="display:none;">0</span>
      </button>
      <button class="control-element btn-reset" onclick="resetMatch()" aria-label="Reiniciar partido">REINICIAR</button>
    </div>

    <!-- CONFIGURACIÓN (resto igual) -->
    <div class="config-section">
      <div class="config-panel">
        <div class="config-title">CONFIGURACIÓN DEL PARTIDO</div>

        <div class="name-input-row">
          <div class="config-label">JUGADOR 1 (EQUIPO A):</div>
          <div class="name-input-group">
            <input type="text" class="name-input" id="jugador1Input" maxlength="15" placeholder="JUGADOR 1" />
            <button class="btn-name" onclick="cambiarJugador(1)">CAMBIAR</button>
          </div>
        </div>

        <div class="name-input-row">
          <div class="config-label">JUGADOR 2 (EQUIPO A):</div>
          <div class="name-input-group">
            <input type="text" class="name-input" id="jugador2Input" maxlength="15" placeholder="JUGADOR 2" />
            <button class="btn-name" onclick="cambiarJugador(2)">CAMBIAR</button>
          </div>
        </div>

        <div class="name-input-row">
          <div class="config-label">JUGADOR 3 (EQUIPO B):</div>
          <div class="name-input-group">
            <input type="text" class="name-input" id="jugador3Input" maxlength="15" placeholder="JUGADOR 3" />
            <button class="btn-name" onclick="cambiarJugador(3)">CAMBIAR</button>
          </div>
        </div>

        <div class="name-input-row">
          <div class="config-label">JUGADOR 4 (EQUIPO B):</div>
          <div class="name-input-group">
            <input type="text" class="name-input" id="jugador4Input" maxlength="15" placeholder="JUGADOR 4" />
            <button class="btn-name" onclick="cambiarJugador(4)">CAMBIAR</button>
          </div>
        </div>

        <div class="config-row">
          <div class="config-label">FORMATO DEL PARTIDO:</div>
          <div class="config-buttons">
            <button class="btn-config" id="sets1" onclick="configurarSets(1)">1 SET</button>
            <button class="btn-config active" id="sets3" onclick="configurarSets(3)">3 SETS</button>
            <button class="btn-config" id="sets5" onclick="configurarSets(5)">5 SETS</button>
          </div>
        </div>

        <div class="config-row">
          <div class="config-label">PUNTO DE ORO:</div>
          <div class="config-buttons">
            <button class="btn-config active" id="oro1" onclick="configurarOro(true)">ACTIVADO</button>
            <button class="btn-config" id="oro0" onclick="configurarOro(false)">DESACTIVADO</button>
          </div>
        </div>
      </div>
    </div>
  </div>

  <script>
    // El JavaScript permanece exactamente igual que en tu versión V5
    let ws;
    let reconnectAttempts = 0;

    function conectarWebSocket() {
      const protocol = location.protocol === 'https:' ? 'wss' : 'ws';
      const url = `${protocol}://${location.host}/ws`;
      console.log('Conectando a', url);
      ws = new WebSocket(url);

      ws.onopen = () => {
        console.log('✓ WebSocket conectado');
        reconnectAttempts = 0;
        actualizarConnectionStatus('Conectado', 'var(--brand)');
      };

      ws.onclose = () => {
        console.log('✗ WebSocket desconectado');
        actualizarConnectionStatus('Desconectado', '#ccc');
        const delay = Math.min(30000, 1000 * 2 ** reconnectAttempts);
        reconnectAttempts++;
        setTimeout(conectarWebSocket, delay);
      };

      ws.onerror = (error) => {
        console.log('✗ Error WebSocket:', error);
        actualizarConnectionStatus('ERROR', '#ff4444');
      };

      ws.onmessage = (event) => {
        try {
          procesarMensaje(String(event.data || '').trim());
        } catch (error) {
          console.error('✗ Error procesando mensaje:', error);
        }
      };
    }

    function actualizarConnectionStatus(texto, color) {
      const el = document.getElementById('connectionStatus');
      if (el) { el.textContent = texto; el.style.color = color; }
    }

    function seguroInt(v, def = 0) {
      const n = parseInt(v, 10);
      return Number.isFinite(n) ? n : def;
    }

    function procesarMensaje(datos) {
      const partes = datos.split(',');
      if (partes.length < 18) {
        console.warn('Mensaje incompleto, recibido', partes.length, 'campos');
        return;
      }

      actualizarTexto('scoreA', partes[0]);
      actualizarTexto('scoreB', partes[1]);

      const juegosA = seguroInt(partes[2]);
      const juegosB = seguroInt(partes[3]);
      const setsA = seguroInt(partes[4]);
      const setsB = seguroInt(partes[5]);
      const servicio = (partes[6] || '').toUpperCase();
      const estado = partes[7] || 'EN JUEGO';
      const maxSets = Math.max(1, Math.min(5, seguroInt(partes[8], 3)));
      const puntoOro = (partes[9] || '') === '1';
      const resultadosSets = partes[10] || '';
      const tiempoJuego = partes[11] || '00:00';
      const ladosInvertidos = (partes[12] || '') === '1';
      const jugador1 = (partes[13] || 'JUGADOR 1').toUpperCase();
      const jugador2 = (partes[14] || 'JUGADOR 2').toUpperCase();
      const jugador3 = (partes[15] || 'JUGADOR 3').toUpperCase();
      const jugador4 = (partes[16] || 'JUGADOR 4').toUpperCase();
      const cantidadHistorial = seguroInt(partes[17], 0);

      actualizarTexto('gameTime', tiempoJuego);
      
      // Actualizar estado del juego con clases CSS apropiadas
      const gameStatusEl = document.getElementById('gameStatus');
      if (gameStatusEl) {
        gameStatusEl.textContent = estado;
        
        // Limpiar clases anteriores
        gameStatusEl.classList.remove('alert', 'match-point');
        
        // Aplicar clases según el estado
        if (estado.includes('BREAK') || estado.includes('GAME') || estado.includes('SET')) {
          gameStatusEl.classList.add('alert');
        } else if (estado.includes('MATCH')) {
          gameStatusEl.classList.add('match-point');
        }
      }

      actualizarTexto('player1', jugador1);
      actualizarTexto('player2', jugador2);
      actualizarTexto('player3', jugador3);
      actualizarTexto('player4', jugador4);

      setPlaceholder('jugador1Input', jugador1);
      setPlaceholder('jugador2Input', jugador2);
      setPlaceholder('jugador3Input', jugador3);
      setPlaceholder('jugador4Input', jugador4);

      actualizarServicio(servicio);
      actualizarSets(maxSets, juegosA, juegosB, setsA, setsB, resultadosSets);
      actualizarConfiguracion(maxSets, puntoOro);
      actualizarControlZ(cantidadHistorial);

      if (ladosInvertidos) {
        const gp = document.querySelector('.giant-points');
        if (gp) gp.style.flexDirection = 'row-reverse';
      } else {
        const gp = document.querySelector('.giant-points');
        if (gp) gp.style.flexDirection = 'row';
      }
    }

    function actualizarTexto(id, valor) {
      const el = document.getElementById(id);
      if (el) el.textContent = valor;
    }

    function setPlaceholder(id, valor) {
      const el = document.getElementById(id);
      if (el && el.placeholder !== valor) el.placeholder = valor;
    }

    function actualizarServicio(servicio) {
      const serveA = document.getElementById('serveA');
      const serveB = document.getElementById('serveB');
      if (!serveA || !serveB) return;
      const a = 'serve-indicator ' + (servicio === 'A' ? 'active' : 'inactive');
      const b = 'serve-indicator ' + (servicio === 'B' ? 'active' : 'inactive');
      serveA.className = a;
      serveB.className = b;
    }

    function actualizarControlZ(cantidadHistorial) {
      const btn = document.getElementById('controlzBtn');
      const badge = document.getElementById('historyCounter');
      if (btn) btn.disabled = cantidadHistorial === 0;
      if (badge) {
        badge.textContent = cantidadHistorial;
        badge.style.display = cantidadHistorial > 0 ? 'flex' : 'none';
      }
    }

    function actualizarSets(maxSets, juegosA, juegosB, setsA, setsB, resultadosSets) {
      const setsHeader = document.getElementById('setsHeader');
      if (setsHeader) {
        setsHeader.style.gridTemplateColumns = `repeat(${maxSets}, 1fr)`;
        setsHeader.innerHTML = Array.from({ length: maxSets }, (_, i) => `<div>SET ${i + 1}</div>`).join('');
      }

      document.querySelectorAll('.sets-scores').forEach((el) => {
        el.style.gridTemplateColumns = `repeat(${maxSets}, 1fr)`;
      });

      const setsParseados = [];
      if (resultadosSets) {
        resultadosSets.split('-').forEach((s) => {
          if (s.includes(':')) {
            const [a, b] = s.split(':');
            setsParseados.push({ a: seguroInt(a), b: seguroInt(b) });
          }
        });
      }

      for (let i = 1; i <= 5; i++) {
        const setA = document.getElementById('setA' + i);
        const setB = document.getElementById('setB' + i);
        if (!setA || !setB) continue;

        if (i <= maxSets) {
          setA.style.display = 'block';
          setB.style.display = 'block';

          const setIndex = i - 1;
          const setActual = setsA + setsB;

          if (setIndex < setActual) {
            const dato = setsParseados[setIndex];
            const a = dato ? dato.a : 0;
            const b = dato ? dato.b : 0;
            setA.textContent = a;
            setB.textContent = b;
            setA.className = 'set-score' + (a > b ? ' won' : '');
            setB.className = 'set-score' + (b > a ? ' won' : '');
          } else if (setIndex === setActual) {
            setA.textContent = String(juegosA);
            setB.textContent = String(juegosB);
            setA.className = 'set-score playing';
            setB.className = 'set-score playing';
          } else {
            setA.textContent = '0';
            setB.textContent = '0';
            setA.className = 'set-score';
            setB.className = 'set-score';
          }
        } else {
          setA.style.display = 'none';
          setB.style.display = 'none';
        }
      }
    }

    function actualizarConfiguracion(maxSets, puntoOro) {
      document.querySelectorAll('.btn-config').forEach((b) => b.classList.remove('active'));
      const btnSets = document.getElementById('sets' + maxSets);
      if (btnSets) btnSets.classList.add('active');
      const oro1 = document.getElementById('oro1');
      const oro0 = document.getElementById('oro0');
      if (puntoOro) {
        if (oro1) oro1.classList.add('active');
        if (oro0) oro0.classList.remove('active');
      }
    )rawliteral";
    
    request->send(200, "text/html", html);
  });
  
  server.begin();
  Serial.println("Servidor iniciado");
  
  enviarEstado();
}

void checkButton(int pin, bool &lastState, bool &currentState, unsigned long &lastDebounceTime, char equipoOriginal) {
  bool reading = digitalRead(pin);
  
  // Variables específicas para cada botón
  unsigned long &buttonPressStart = (pin == buttonA) ? buttonPressStartA : buttonPressStartB;
  bool &buttonHeld = (pin == buttonA) ? buttonHeldA : buttonHeldB;
  bool &controlZActivated = (pin == buttonA) ? controlZActivatedA : controlZActivatedB;
  
  if (reading != lastState) {
    lastDebounceTime = millis();
  }
  
  if ((millis() - lastDebounceTime) > debounceDelay) {
    if (reading != currentState) {
      currentState = reading;
      
      if (currentState == LOW) {
        // Botón presionado - iniciar contador
        buttonPressStart = millis();
        buttonHeld = true;
        controlZActivated = false;
        Serial.println("Botón " + String(equipoOriginal) + " presionado - iniciando contador");
        
      } else {
        // Botón liberado
        if (buttonHeld && !controlZActivated) {
          // Si se liberó antes de 3 segundos y no se hizo Control Z, sumar punto
          unsigned long holdTime = millis() - buttonPressStart;
          if (holdTime < HOLD_TIME) {
            // Leer el estado del switch para determinar qué equipo
            bool switchActual = digitalRead(switchLados);
            
            // Si el switch cambió de estado, actualizar la variable global
            if (switchActual != lastSwitchState) {
              ladosInvertidos = (switchActual == LOW);
              lastSwitchState = switchActual;
              Serial.println("Switch cambió - Lados " + String(ladosInvertidos ? "INVERTIDOS (B <> A)" : "NORMALES (A <> B)"));
              enviarEstado();
            }
            
            char equipoFinal;
            if (!ladosInvertidos) {
              equipoFinal = equipoOriginal;  // Normal: A=A, B=B
            } else {
              equipoFinal = (equipoOriginal == 'A') ? 'B' : 'A';  // Invertido: A=B, B=A
            }
            
            Serial.println("Botón liberado < 3s: SUMAR punto para " + String(equipoFinal));
            Serial.println("Lados: " + String(ladosInvertidos ? "INVERTIDOS (B <> A)" : "NORMALES (A <> B)"));
            puntoPara(equipoFinal);
          }
        }
        buttonHeld = false;
        controlZActivated = false;
      }
    }
    
    // Verificar si se mantiene presionado por más de 3 segundos para CONTROL Z
    if (currentState == LOW && buttonHeld && !controlZActivated) {
      unsigned long holdTime = millis() - buttonPressStart;
      if (holdTime >= HOLD_TIME) {
        Serial.println("Botón " + String(equipoOriginal) + " mantenido > 3s: CONTROL Z");
        controlZ();
        controlZActivated = true;  // Evitar múltiples Control Z
      }
    }
  }
  
  lastState = reading;
}

void loop() {
  // *** NUEVO: Manejar OTA - ESTO ES CRÍTICO ***
  ArduinoOTA.handle();
  
  // Verificar si la conexión WiFi se perdió
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Conexión WiFi perdida. Intentando reconectar...");
    bool reconectado = conectarWiFi();
    if (!reconectado) {
      Serial.println("ERROR: No se pudo reconectar al router");
      Serial.println("REINICIANDO EN 5 SEGUNDOS...");
      delay(5000);
      ESP.restart();
    } else {
      Serial.println("Reconexión exitosa - Reiniciando OTA...");
      ArduinoOTA.begin();
    }
  }
  
  checkButton(buttonA, lastButtonStateA, buttonStateA, lastDebounceTimeA, 'A');
  checkButton(buttonB, lastButtonStateB, buttonStateB, lastDebounceTimeB, 'B');
  
  // Verificar cambios en el switch de lados sin necesidad de presionar botones
  bool switchActual = digitalRead(switchLados);
  if (switchActual != lastSwitchState) {
    ladosInvertidos = (switchActual == LOW);  // LÓGICA INVERTIDA: LOW = invertido
    lastSwitchState = switchActual;
    Serial.println("Switch cambió independientemente - Lados " + String(ladosInvertidos ? "INVERTIDOS (B <> A)" : "NORMALES (A <> B)"));
    enviarEstado(); // Enviar actualización inmediata
  }
  
  ws.cleanupClients();
  
  static unsigned long lastInfo = 0;
  if (millis() - lastInfo > 30000) {
    String ip = WiFi.localIP().toString();
    String estado = WiFi.status() == WL_CONNECTED ? "Conectado" : "Desconectado";
    
    Serial.println("=== STATUS GENERAL ===");
    Serial.println("Modo: Cliente WiFi (" + estado + ")");
    Serial.println("Red: " + String(ssid_router));
    Serial.println("IP FIJA: " + ip);
    Serial.println("Gateway: " + WiFi.gatewayIP().toString());
    Serial.println("DNS: " + WiFi.dnsIP().toString());
    Serial.println("OTA: Habilitado en " + String(ota_hostname) + ".local:3232");
    Serial.println("WebSocket clientes: " + String(ws.count()));
    Serial.println("Equipo A: " + jugador1 + " / " + jugador2);
    Serial.println("Equipo B: " + jugador3 + " / " + jugador4);
    Serial.println("Configuracion actual: " + String(maxSets) + " sets, Punto oro: " + String(puntoDeOro ? "SI" : "NO"));
    Serial.println("Tiempo de juego: " + formatearTiempo(tiempoJuego));
    Serial.println("Lados: " + String(ladosInvertidos ? "INVERTIDOS (B <> A)" : "NORMALES (A <> B)"));
    Serial.println("Historial: " + String(cantidadHistorial) + "/" + String(MAX_HISTORIAL));
    Serial.println("CONTROL Z disponible desde:");
    Serial.println("- Botón A físico (3+ segundos)");
    Serial.println("- Botón B físico (3+ segundos)");
    Serial.println("- Botón web (click)");
    
    // Verificar que la IP sigue siendo la correcta
    if (ip == "192.168.4.203") {
      Serial.println("✓ IP FIJA CONFIRMADA: 192.168.4.203");
    } else {
      Serial.println("⚠ ADVERTENCIA: IP cambió a " + ip);
    }
    
    Serial.println("======================");
    lastInfo = millis();
  }
}