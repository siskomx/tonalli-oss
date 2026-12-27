// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
struct Strings {
    const char *quick[3], *write, *settings, *name, *group, *showCode, *newGroup, *joinGroup, *longRange, *calibrate,
        *language, *noGroup, *codeHelp, *badCode, *replaceGroup, *yes, *cancel, *sending, *delivered, *failed, *storage, *pin,
        *phone, *me, *people, *back, *full, *here, *wifiOff, *wifiSearch, *wifiNone, *wifiPassword, *wifiStop, *wifiJoining, *wifiJoined, *ai, *books, *askAi, *askBooks, *needTonalli, *thinking,
        *asksOff, *noModel, *busy, *nothing, *sentPlace, *webPage, *webHelp, *points[8], *updating, *updateFailed, *unconfirmed, *findUpdate, *finding, *noUpdate, *current, *newer;
};
static const Strings kEnglish = {
    {"I'm OK", "!! Need help", "!! Come home"}, "Write a message", "Settings", "My name", "Group", "Show group code", "Create a new group",
    "Join with a code", "Long range (slower)", "Adjust touch", "Español",
    "No group yet. Create one here, or join with the code from another board.",
    "Type this code on the other board. Anyone who has it can read and write messages.", "That code is not right. Check it and try again.",
    "This board will leave its current group. Continue?", "Yes", "Cancel", "Sending", "Delivered", "Not delivered",
    "This board could not save. The message was not sent.", "Type this code on the other device:",
    "Tonalli", "Me", "nearby", "Back", "Too many messages waiting. Try again soon.", "Received on this board",
    "Wi-Fi: off", "Looking for networks...", "No networks found. This board needs a 2.4 GHz network.", "Wi-Fi password", "Turn Wi-Fi off", "not joined yet", "joined",
    "AI", "Books", "Ask the AI (it can be wrong)", "Search the books", "Connect Tonalli to this board first.", "Asked Tonalli. The answer appears here.",
    "In Tonalli, open Chat > People by radio and allow this board's questions.", "No AI model is on in Tonalli.", "Tonalli is busy. Try again soon.", "Nothing found.",
    "My location", "Page for browsers", "Open this address on the same Wi-Fi:", {"N", "NE", "E", "SE", "S", "SW", "W", "NW"},
    "Updating. Do not turn off.", "The update was refused or stopped. Nothing changed.",
    "Tonalli did not confirm", "Check for updates", "Looking for an update...", "No update file was found. Check the Wi-Fi and the address saved on the page.", "This is already the newest version.", "Install this version?"};
static const Strings kSpanish = {
    {"Estoy bien", "!! Necesito ayuda", "!! Ven a casa"}, "Escribe un mensaje", "Ajustes", "Mi nombre", "Grupo", "Ver código del grupo", "Crear un grupo nuevo",
    "Unirme con un código", "Largo alcance (más lento)", "Ajustar la pantalla táctil", "English",
    "Aún no hay grupo. Crea uno aquí o únete con el código de otra placa.",
    "Escribe este código en la otra placa. Quien lo tenga puede leer y escribir mensajes.", "El código no es correcto. Revísalo e inténtalo de nuevo.",
    "Esta placa saldrá de su grupo actual. ¿Continuar?", "Sí", "Cancelar", "Enviando", "Entregado", "No entregado",
    "La placa no pudo guardar. El mensaje no se envió.", "Escribe este código en el otro dispositivo:",
    "Tonalli", "Yo", "cerca", "Volver", "Hay muchos mensajes en espera. Inténtalo en un momento.", "Recibido en esta placa",
    "Wi-Fi: apagado", "Buscando redes...", "No se encontraron redes. Esta placa necesita una red de 2.4 GHz.", "Contraseña del Wi-Fi", "Apagar el Wi-Fi", "aún sin conexión", "conectado",
    "IA", "Libros", "Pregunta a la IA (puede equivocarse)", "Buscar en los libros", "Primero conecta Tonalli con esta placa.", "Pregunta enviada. La respuesta aparecerá aquí.",
    "En Tonalli, abre Chat > Personas por radio y permite las preguntas de esta placa.", "No hay un modelo de IA activo en Tonalli.", "Tonalli está ocupado. Inténtalo en un momento.", "No se encontró nada.",
    "Mi ubicación", "Página para navegadores", "Abre esta dirección en el mismo Wi-Fi:", {"N", "NE", "E", "SE", "S", "SO", "O", "NO"},
    "Actualizando. No la apagues.", "La actualización se rechazó o se detuvo. Nada cambió.",
    "Tonalli no confirmó", "Buscar actualizaciones", "Buscando una actualización...", "No se encontró un archivo de actualización. Revisa el Wi-Fi y la dirección guardada en la página.", "Ya es la versión más reciente.", "¿Instalar esta versión?"};
