#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <functional>

/**
 * @class WiFiDebugServer
 * @brief Servicio ligero de depuracion remota por Wi-Fi (coexistencia segura con NimBLE):
 *        - Consola Web en vivo (HTTP puerto 80) en http://lifefitness-bridge.local
 *        - Telnet interactivo en vivo (TCP puerto 23)
 *        - Actualizacion de firmware por Wi-Fi (ArduinoOTA)
 *        - Credenciales persistentes en NVS (Preferences) con fallback opcional wifi_secrets.h
 */
class WiFiDebugServer {
public:
    using CommandHandler   = std::function<void(const String&)>;
    using TelemetryBuilder = std::function<String()>;
    using HardwareBuilder  = std::function<String()>;
    using OtaStateHandler  = std::function<void(bool)>;

    WiFiDebugServer();

    void begin(CommandHandler onCommand, TelemetryBuilder onTelemetry,
               const char* hostname = "lifefitness-bridge");
    void setHardwareBuilder(HardwareBuilder builder) { _onHardware = builder; }
    void setOtaStateHandler(OtaStateHandler handler) { _onOtaState = handler; }

    /**
     * @brief Procesa eventos Wi-Fi, WebServer, Telnet y OTA sin bloquear el loop principal.
     */
    void update();

    // Gestion de credenciales y estado (NVS)
    bool setCredentials(const String& ssid, const String& password);
    void clearCredentials();
    void setEnabled(bool enabled);

    bool isEnabled() const { return _enabled; }
    bool hasCredentials() const { return _ssid.length() > 0; }
    bool isConnected() const { return WiFi.status() == WL_CONNECTED; }
    bool isOtaInProgress() const { return _otaInProgress; }

    String getSSID() const { return _ssid; }
    String getHostname() const { return _hostname; }
    String getIP() const { return isConnected() ? WiFi.localIP().toString() : String("0.0.0.0"); }
    int32_t getRSSI() const { return isConnected() ? WiFi.RSSI() : 0; }

    void printStatus() const;

private:
    Preferences      _prefs;
    WebServer        _webServer;
    WiFiServer       _telnetServer;
    WiFiClient       _telnetClient;

    CommandHandler   _onCommand;
    TelemetryBuilder _onTelemetry;
    HardwareBuilder  _onHardware;
    OtaStateHandler  _onOtaState;

    String           _hostname;
    String           _ssid;
    String           _password;
    bool             _enabled;
    bool             _servicesStarted;
    bool             _otaInProgress;

    unsigned long    _lastReconnectMs;
    uint32_t         _lastTelnetSeq;
    String           _telnetLineBuf;
    uint8_t          _iacSkipCount;

    void loadConfig();
    void startStationConnection();
    void startNetworkServices();
    void stopNetworkServices();
    void handleTelnet();
    void setupWebRoutes();
};
