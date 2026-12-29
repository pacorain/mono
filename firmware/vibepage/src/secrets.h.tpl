#pragma once
//
// Rendered with the 1Password CLI:
//   op inject -i src/secrets.h.tpl -o src/secrets.h
// `src/secrets.h` is gitignored so your credentials stay out of the repo.
// See the README's "Secrets" section for the vault items this expects.
//

#define WIFI_SSID      "{{ op://Homelab/vibepage-wifi/username }}"
#define WIFI_PASSWORD  "{{ op://Homelab/vibepage-wifi/password }}"

#define MQTT_HOST      "{{ op://Homelab/vibepage-mqtt/host }}"
#define MQTT_PORT      1883
// Set both to "" if your broker allows anonymous connections.
#define MQTT_USER      "{{ op://Homelab/vibepage-mqtt/username }}"
#define MQTT_PASSWORD  "{{ op://Homelab/vibepage-mqtt/password }}"
