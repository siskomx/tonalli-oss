// The chat server and local adapter reply in English; show their known messages in the app language.
const spanish = {
  'Administrator required': 'Se necesita al menos un administrador.',
  'Broker is full': 'El servidor está lleno. Inténtalo más tarde.',
  'Chat connection unavailable': 'La conexión de Chat no está disponible.',
  'Chat is busy; try again shortly': 'El Chat está ocupado. Inténtalo en un momento.',
  'Chat unavailable': 'El Chat no está disponible.',
  'Could not connect. Check the address, certificate and credentials.': 'No se pudo conectar. Revisa la dirección, el certificado y los datos de acceso.',
  'Duplicate room or user': 'Ya existe una sala o un usuario con ese nombre.',
  'Encrypted saved connections unavailable': 'No se pueden usar las conexiones guardadas cifradas.',
  'Invalid connection address': 'La dirección de conexión no es válida.',
  'Invalid connection details': 'La configuración de conexión no es válida.',
  'Invalid connection file': 'El archivo de conexión no es válido.',
  'Invalid request': 'La solicitud no es válida.',
  'Invalid room': 'La sala no es válida.',
  'Invalid room permission': 'El permiso de la sala no es válido.',
  'Invalid user': 'El usuario no es válido.',
  'Only a gateway can bridge radio traffic': 'Solo una pasarela puede conectar la radio.',
  'Permission denied': 'Acceso denegado. Revisa el usuario y la contraseña o pide permiso al propietario.',
  'Please wait before sending again': 'Espera un momento antes de volver a enviar.',
  'Room names must be distinct': 'Cada sala debe tener un nombre distinto.',
  'Shorten the message for the connected radio': 'Acorta el mensaje para la radio conectada.',
  'Sign in to Chat': 'Inicia sesión en el Chat.',
  'Sign out before joining another invitation': 'Cierra la sesión antes de usar otra invitación.',
  'Too many attempts. Wait a minute and try again.': 'Demasiados intentos. Espera un minuto e inténtalo de nuevo.',
  'Too many bridges': 'Hay demasiados puentes de radio.',
  'Too many pending invitations': 'Hay demasiadas invitaciones pendientes.',
};
export function chatError(message, language) {
  if (language !== 'es' || !message) return message;
  return Object.hasOwn(spanish, message) ? spanish[message] : 'No se pudo completar la acción. Inténtalo de nuevo.';
}
