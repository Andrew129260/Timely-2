var Clay = require('@rebble/clay');
var fullClayConfig = require('./config.json');

var detectedPlatform = null;
var detectedModel = null;
var clayInstance = null;
var clayInstancePlatform = null;

function getWatchPlatform() {
  try {
    if (typeof Pebble !== 'undefined' && typeof Pebble.getActiveWatchInfo === 'function') {
      var info = Pebble.getActiveWatchInfo();
      if (info && info.platform) {
        detectedPlatform = info.platform;
        detectedModel = info.model || null;
        return detectedPlatform;
      }
    }
  } catch (ignore) {}
  return detectedPlatform;
}

function isEmeryWatch() {
  return getWatchPlatform() === 'emery';
}

function supportsComplications() {
  var platform = getWatchPlatform();
  return platform === 'basalt' || platform === 'diorite' ||
         platform === 'flint' || platform === 'emery';
}

function isColorWatch() {
  var platform = getWatchPlatform();
  return platform === 'basalt' || platform === 'emery';
}

function hasHeartRateSensor() {
  var platform = getWatchPlatform();
  return platform === 'emery' ||
         (platform === 'diorite' && detectedModel !== null &&
          !/(^|_)se(_|$)/.test(String(detectedModel).toLowerCase()));
}

function buildClayConfig() {
  return fullClayConfig.map(function (section) {
    if (section.capabilities && section.capabilities.indexOf('COLOR') !== -1 && !isColorWatch()) {
      return null;
    }
    if (!section.items) {
      return section;
    }
    var clone = {};
    Object.keys(section).forEach(function (k) {
      // Capabilities are filtered explicitly above; drop the key so older Clay
      // versions cannot reject Emery or choke if meta.activeWatchInfo is missing.
      if (k === 'capabilities') {
        return;
      }
      clone[k] = section[k];
    });
    clone.items = section.items.filter(function (item) {
      if (item.messageKey === 'complication_mode') { return supportsComplications(); }
      if (item.messageKey === 'tap_to_cycle') { return isEmeryWatch(); }
      return true;
    }).map(function (item) {
      if (item.messageKey !== 'complication_mode' || hasHeartRateSensor()) { return item; }
      var filtered = {};
      Object.keys(item).forEach(function (key) { filtered[key] = item[key]; });
      filtered.options = item.options.filter(function (option) { return String(option.value) !== '2'; });
      return filtered;
    });
    return clone;
  }).filter(function (section) { return !!section; });
}

function getClay() {
  var targetKey = String(getWatchPlatform() || 'unknown') + '/' + String(detectedModel || '');
  if (!clayInstance || clayInstancePlatform !== targetKey) {
    // No custom color code is loaded for monochrome or unknown watches.
    var customFn = isColorWatch() ? require('./custom-clay') : null;
    clayInstance = new Clay(buildClayConfig(), customFn, { autoHandleEvents: false });
    clayInstancePlatform = targetKey;
  }
  return clayInstance;
}

// Each time the page opens, rebuild Clay with color pickers holding the colors
// readable on either background; the page shows only those readable in the
// current Dark/Light mode. Saved colors outside that set are kept as extra
// swatches so they are not reset.
var COLOR_KEYS = ['color_time', 'color_date', 'color_today', 'color_accent'];

function buildClay(settings) {
  var colorWatch = isColorWatch();
  var config = JSON.parse(JSON.stringify(buildClayConfig()));
  var customFn = null;
  var readable = null;
  if (colorWatch) {
    // Load color-only modules when actually opening a color watch's page.
    var palette = require('./palette');
    customFn = require('./custom-clay');
    var saved = COLOR_KEYS.map(function (key) { return settings[key]; });
    config.forEach(function (section) {
      (section.items || []).forEach(function (item) {
        if (item.type === 'color' && COLOR_KEYS.indexOf(item.messageKey) !== -1) {
          item.layout = palette.buildPalette(saved);
        }
      });
    });
    readable = { dark: palette.readable(true), light: palette.readable(false) };
  }
  var rebuilt = new Clay(config, customFn, { autoHandleEvents: false });
  var meta = JSON.parse(JSON.stringify(getClay().meta || {}));
  try {
    if (typeof Pebble !== 'undefined' && typeof Pebble.getActiveWatchInfo === 'function') {
      var activeInfo = Pebble.getActiveWatchInfo();
      if (activeInfo) {
        meta.activeWatchInfo = activeInfo;
      }
    }
  } catch (ignore) {}
  meta.userData = readable ? { readable: readable } : {};
  rebuilt.meta = meta;
  clayInstance = rebuilt;
  return rebuilt;
}

var translations = {
  EN: { trans_connected: 'Linked', trans_disconnected: 'No Link', trans_abbr_sunday: 'Su', trans_abbr_monday: 'Mo', trans_abbr_tuesday: 'Tu', trans_abbr_wedsday: 'We', trans_abbr_thursday: 'Th', trans_abbr_friday: 'Fr', trans_abbr_saturday: 'Sa', trans_january: 'January', trans_february: 'February', trans_march: 'March', trans_april: 'April', trans_may: 'May', trans_june: 'June', trans_july: 'July', trans_august: 'August', trans_september: 'September', trans_october: 'October', trans_november: 'November', trans_december: 'December', trans_sunday: 'Sunday', trans_monday: 'Monday', trans_tuesday: 'Tuesday', trans_wedsday: 'Wednesday', trans_thursday: 'Thursday', trans_friday: 'Friday', trans_saturday: 'Saturday' },

  DA: { trans_connected: 'Forbundet', trans_disconnected: 'Afbrudt', trans_abbr_sunday: 'Sø', trans_abbr_monday: 'Ma', trans_abbr_tuesday: 'Ti', trans_abbr_wedsday: 'On', trans_abbr_thursday: 'To', trans_abbr_friday: 'Fr', trans_abbr_saturday: 'Lø', trans_january: 'Januar', trans_february: 'Februar', trans_march: 'Marts', trans_april: 'April', trans_may: 'Maj', trans_june: 'Juni', trans_july: 'Juli', trans_august: 'August', trans_september: 'September', trans_october: 'Oktober', trans_november: 'November', trans_december: 'Desember', trans_sunday: 'Søndag', trans_monday: 'Mandag', trans_tuesday: 'Tirsdag', trans_wedsday: 'Onsdag', trans_thursday: 'Torsdag', trans_friday: 'Fredag', trans_saturday: 'Lørdag' },

  NL: { trans_connected: 'Verbonden', trans_disconnected: 'Geen link', trans_abbr_sunday: 'Zo', trans_abbr_monday: 'Ma', trans_abbr_tuesday: 'Di', trans_abbr_wedsday: 'Wo', trans_abbr_thursday: 'Do', trans_abbr_friday: 'Vr', trans_abbr_saturday: 'Za', trans_january: 'Januari', trans_february: 'Februari', trans_march: 'Maart', trans_april: 'April', trans_may: 'Mei', trans_june: 'Juni', trans_july: 'Juli', trans_august: 'Augustus', trans_september: 'September', trans_october: 'Oktober', trans_november: 'November', trans_december: 'December', trans_sunday: 'Zondag', trans_monday: 'Maandag', trans_tuesday: 'Dinsdag', trans_wedsday: 'Woensdag', trans_thursday: 'Donderdag', trans_friday: 'Vrijdag', trans_saturday: 'Zaterdag' },

  FI: { trans_connected: 'Kytketty', trans_disconnected: 'Katkaistu', trans_abbr_sunday: 'Su', trans_abbr_monday: 'Ma', trans_abbr_tuesday: 'Ti', trans_abbr_wedsday: 'Ke', trans_abbr_thursday: 'To', trans_abbr_friday: 'Pe', trans_abbr_saturday: 'La', trans_january: 'Tammikuu', trans_february: 'Helmikuu', trans_march: 'Maaliskuu', trans_april: 'Huhtikuu', trans_may: 'Toukokuu', trans_june: 'Kesäkuu', trans_july: 'Heinäkuu', trans_august: 'Elokuu', trans_september: 'Syyskuu', trans_october: 'Lokakuu', trans_november: 'Marraskuu', trans_december: 'Joulukuu', trans_sunday: 'Sunnuntai', trans_monday: 'Maanantai', trans_tuesday: 'Tiistai', trans_wedsday: 'Keskiviikko', trans_thursday: 'Torstai', trans_friday: 'Perjantai', trans_saturday: 'Lauantai' },

  FR: { trans_connected: 'Connecté', trans_disconnected: 'Sans lien', trans_abbr_sunday: 'Di', trans_abbr_monday: 'Lu', trans_abbr_tuesday: 'Ma', trans_abbr_wedsday: 'Me', trans_abbr_thursday: 'Je', trans_abbr_friday: 'Ve', trans_abbr_saturday: 'Sa', trans_january: 'Janvier', trans_february: 'Février', trans_march: 'Mars', trans_april: 'Avril', trans_may: 'Mai', trans_june: 'Juin', trans_july: 'Juillet', trans_august: 'Août', trans_september: 'Septembre', trans_october: 'Octobre', trans_november: 'Novembre', trans_december: 'Décembre', trans_sunday: 'Dimanche', trans_monday: 'Lundi', trans_tuesday: 'Mardi', trans_wedsday: 'Mercredi', trans_thursday: 'Jeudi', trans_friday: 'Vendredi', trans_saturday: 'Samedi' },

  DE: { trans_connected: 'Verbunden', trans_disconnected: 'Getrennt', trans_abbr_sunday: 'So', trans_abbr_monday: 'Mo', trans_abbr_tuesday: 'Di', trans_abbr_wedsday: 'Mi', trans_abbr_thursday: 'Do', trans_abbr_friday: 'Fr', trans_abbr_saturday: 'Sa', trans_january: 'Januar', trans_february: 'Februar', trans_march: 'März', trans_april: 'April', trans_may: 'Mai', trans_june: 'Juni', trans_july: 'Juli', trans_august: 'August', trans_september: 'September', trans_october: 'Oktober', trans_november: 'November', trans_december: 'Dezember', trans_sunday: 'Sonntag', trans_monday: 'Montag', trans_tuesday: 'Dienstag', trans_wedsday: 'Mittwoch', trans_thursday: 'Donnerstag', trans_friday: 'Freitag', trans_saturday: 'Samstag' },

  IT: { trans_connected: 'Connesso', trans_disconnected: 'Sconnesso', trans_abbr_sunday: 'Do', trans_abbr_monday: 'Lu', trans_abbr_tuesday: 'Ma', trans_abbr_wedsday: 'Me', trans_abbr_thursday: 'Gi', trans_abbr_friday: 'Ve', trans_abbr_saturday: 'Sa', trans_january: 'Gennaio', trans_february: 'Febbraio', trans_march: 'Marzo', trans_april: 'Aprile', trans_may: 'Maggio', trans_june: 'Giugno', trans_july: 'Luglio', trans_august: 'Agosto', trans_september: 'Settembre', trans_october: 'Ottobre', trans_november: 'Novembre', trans_december: 'Dicembre', trans_sunday: 'Domenica', trans_monday: 'Lunedì', trans_tuesday: 'Martedì', trans_wedsday: 'Mercoledì', trans_thursday: 'Giovedì', trans_friday: 'Venerdì', trans_saturday: 'Sabato' },

  NO: { trans_connected: 'Tilkoblet', trans_disconnected: 'Frakoblet', trans_abbr_sunday: 'Sø', trans_abbr_monday: 'Ma', trans_abbr_tuesday: 'Ti', trans_abbr_wedsday: 'On', trans_abbr_thursday: 'To', trans_abbr_friday: 'Fr', trans_abbr_saturday: 'Lø', trans_january: 'Januar', trans_february: 'Februar', trans_march: 'Mars', trans_april: 'April', trans_may: 'Mai', trans_june: 'Juni', trans_july: 'Juli', trans_august: 'August', trans_september: 'September', trans_october: 'Oktober', trans_november: 'November', trans_december: 'Desember', trans_sunday: 'Søndag', trans_monday: 'Mandag', trans_tuesday: 'Tirsdag', trans_wedsday: 'Onsdag', trans_thursday: 'Torsdag', trans_friday: 'Fredag', trans_saturday: 'Lørdag' },

  PT: { trans_connected: 'Conectado', trans_disconnected: 'Sem link', trans_abbr_sunday: 'Do', trans_abbr_monday: 'Sg', trans_abbr_tuesday: 'Te', trans_abbr_wedsday: 'Qr', trans_abbr_thursday: 'Qi', trans_abbr_friday: 'Sx', trans_abbr_saturday: 'Sb', trans_january: 'Janeiro', trans_february: 'Fevereiro', trans_march: 'Março', trans_april: 'Abril', trans_may: 'Maio', trans_june: 'Junho', trans_july: 'Julho', trans_august: 'Agosto', trans_september: 'Setembro', trans_october: 'Outubro', trans_november: 'Novembro', trans_december: 'Dezembro', trans_sunday: 'Domingo', trans_monday: 'Segunda', trans_tuesday: 'Terça', trans_wedsday: 'Quarta', trans_thursday: 'Quinta', trans_friday: 'Sexta', trans_saturday: 'Sábado' },

  ES: { trans_connected: 'Conectado', trans_disconnected: 'Sin link', trans_abbr_sunday: 'Do', trans_abbr_monday: 'Lu', trans_abbr_tuesday: 'Ma', trans_abbr_wedsday: 'Mi', trans_abbr_thursday: 'Ju', trans_abbr_friday: 'Vi', trans_abbr_saturday: 'Sa', trans_january: 'Enero', trans_february: 'Febrero', trans_march: 'Marzo', trans_april: 'Abril', trans_may: 'Mayo', trans_june: 'Junio', trans_july: 'Julio', trans_august: 'Agosto', trans_september: 'Septiembre', trans_october: 'Octubre', trans_november: 'Noviembre', trans_december: 'Diciembre', trans_sunday: 'Domingo', trans_monday: 'Lunes', trans_tuesday: 'Martes', trans_wedsday: 'Miércoles', trans_thursday: 'Jueves', trans_friday: 'Viernes', trans_saturday: 'Sábado' },

  SV: { trans_connected: 'Ansluten', trans_disconnected: 'Frånkoppl', trans_abbr_sunday: 'Sö', trans_abbr_monday: 'Må', trans_abbr_tuesday: 'Ti', trans_abbr_wedsday: 'On', trans_abbr_thursday: 'To', trans_abbr_friday: 'Fr', trans_abbr_saturday: 'Lö', trans_january: 'Januari', trans_february: 'Februari', trans_march: 'Mars', trans_april: 'April', trans_may: 'Maj', trans_june: 'Juni', trans_july: 'Juli', trans_august: 'Augusti', trans_september: 'September', trans_october: 'Oktober', trans_november: 'November', trans_december: 'December', trans_sunday: 'Söndag', trans_monday: 'Måndag', trans_tuesday: 'Tisdag', trans_wedsday: 'Onsdag', trans_thursday: 'Torsdag', trans_friday: 'Fredag', trans_saturday: 'Lördag' }
};

var CLIMACON = {
  'cloud': '!',
  'cloud_day': '"',
  'cloud_night': '#',
  'rain': '$',
  'showers': "'",
  'downpour': '*',
  'drizzle': '-',
  'hail': '3',
  'flurries': '6',
  'snow': '9',
  'fog': '<',
  'lightning': 'F',
  'sun': 'I',
  'moon': 'N'
};

var WMOclimacon = {
  0: CLIMACON['sun'],
  1: CLIMACON['sun'],
  2: CLIMACON['cloud_day'],
  3: CLIMACON['cloud'],
  45: CLIMACON['fog'],
  48: CLIMACON['fog'],
  51: CLIMACON['drizzle'],
  53: CLIMACON['drizzle'],
  55: CLIMACON['drizzle'],
  56: CLIMACON['hail'],
  57: CLIMACON['hail'],
  61: CLIMACON['rain'],
  63: CLIMACON['rain'],
  65: CLIMACON['downpour'],
  66: CLIMACON['hail'],
  67: CLIMACON['hail'],
  71: CLIMACON['snow'],
  73: CLIMACON['snow'],
  75: CLIMACON['snow'],
  77: CLIMACON['flurries'],
  80: CLIMACON['showers'],
  81: CLIMACON['showers'],
  82: CLIMACON['downpour'],
  85: CLIMACON['snow'],
  86: CLIMACON['snow'],
  95: CLIMACON['lightning'],
  96: CLIMACON['lightning'],
  99: CLIMACON['lightning']
};

// The watch owns weather scheduling. The phone tracks its own battery via the
// built-in phone/phone_state plugin (Android + iOS in Pebble app 2.0+) and
// falls back to navigator.getBattery() on older Android companion apps.
var batteryIntervalId = null;
var batteryFallbackTimerId = null;
var batteryDeferredTimerId = null;
var batteryPluginRetryTimerId = null;
var batteryPluginSub = null;
var batteryPluginLogged = false;
var batteryPluginRetryAfter = 0;
var latestPluginBattery = null;
var batteryBusy = false;
var lastBatterySent = null;
var lastBatterySentTime = 0;
var lastCoordinates = null;
var useCelsius = false;
var weatherJob = null;
var weatherGeneration = 0;
var weatherRetryAfter = 0;
var weatherShown = false;

var LOCATION_CACHE_MS = 60 * 60000;
var PLUGIN_ERROR_BACKOFF_MS = 30 * 60000;
var PERMISSION_DENIED_BACKOFF_MS = 30 * 60000;
var permissionDeniedLogged = {};

var messageQueue = [];
var activeMessage = null;
var messageRetryTimerId = null;
var settingsByKey = {};
var pendingConfiguration = null;

fullClayConfig.forEach(function (section) {
  (section.items || []).forEach(function (item) {
    if (item.messageKey) {
      settingsByKey[item.messageKey] = item;
    }
  });
});

function hasPluginBattery() {
  return (
    typeof Pebble !== 'undefined' &&
    typeof Pebble.subscribeToSource === 'function'
  );
}

function hasNavigatorBattery() {
  return (
    typeof navigator !== 'undefined' &&
    typeof navigator.getBattery === 'function'
  );
}

function isPhoneBatterySupported() {
  return hasPluginBattery() || hasNavigatorBattery();
}

function storedJSON(key, fallback) {
  try {
    return JSON.parse(localStorage.getItem(key)) || fallback;
  } catch (error) {
    return fallback;
  }
}

function saveJSON(key, value) {
  try {
    localStorage.setItem(key, JSON.stringify(value));
  } catch (error) {
    console.warn('Storage error: ' + error);
  }
}

function safeSetItem(key, value) {
  try {
    localStorage.setItem(key, value);
  } catch (error) {
    console.warn('Storage error: ' + error);
  }
}

function safeRemoveItem(key) {
  try {
    localStorage.removeItem(key);
  } catch (ignore) {}
}

function has(object, key) {
  return Object.prototype.hasOwnProperty.call(object, key);
}

function finiteNumber(value) {
  return typeof value === 'number' && isFinite(value);
}

function normalizeSettings(raw) {
  var settings = {};

  raw = raw && typeof raw === 'object' ? raw : {};

  Object.keys(settingsByKey).forEach(function (key) {
    var item = settingsByKey[key];
    var value = has(raw, key) ? raw[key] : item.defaultValue;

    if (
      value &&
      typeof value === 'object' &&
      has(value, 'value')
    ) {
      value = value.value;
    }

    // The previous DD.MM.YYYY UI accidentally stored 1; its C format is 215.
    if (
      key === 'intl_fmt_date' &&
      String(value) === '1'
    ) {
      value = '215';
    }

    if (item.type === 'toggle') {
      value =
        value === true ||
        value === 1 ||
        value === '1';
    } else if (item.type === 'color') {
      // Colors are RGB integers; the config defaults are hex strings.
      if (typeof value === 'string') {
        value = parseInt(value.replace(/^(#|0x)/i, ''), 16);
      }

      if (!finiteNumber(value)) {
        value = parseInt(item.defaultValue, 16);
      }
    } else if (item.options) {
      var valid = item.options.some(function (option) {
        return String(option.value) === String(value);
      });

      if (
        key === 'weather_update' &&
        /^\d+$/.test(String(value))
      ) {
        var interval = Number(value);
        valid =
          interval === 0 ||
          interval === 10 ||
          interval === 15 ||
          interval === 30 ||
          interval === 60;
      }

      if (
        key === 'PhoneBatteryInterval' &&
        /^\d+$/.test(String(value))
      ) {
        var batteryInterval = Number(value);
        valid =
          batteryInterval === 10 ||
          batteryInterval === 30 ||
          batteryInterval === 60;
      }

      if (!valid) {
        value = item.defaultValue;
      }
    }

    if (
      typeof value === 'string' &&
      /^-?\d+$/.test(value)
    ) {
      value = parseInt(value, 10);
    }

    if (key === 'track_battery' && !isPhoneBatterySupported()) {
      value = 0;
    }

    settings[key] = value;
  });

  return settings;
}

function readSettings() {
  return normalizeSettings(
    storedJSON('clay-settings', {})
  );
}

function numberBoolean(value) {
  return (
    value === true ||
    value === 1 ||
    value === '1'
  ) ? 1 : 0;
}

function weatherNeededByPhone(settings) {
  if (!settings.weather_update) {
    return false;
  }
  if (supportsComplications()) {
    return settings.complication_mode === 1 || settings.complication_mode === 4;
  }
  return true;
}

// Only one AppMessage is outstanding. Coalesce queued status updates and retry
// delivery failures a maximum of three times, with increasing delays.
function enqueueMessage(
  tag,
  data,
  onSuccess,
  onFailure
) {
  for (
    var i = 0;
    i < messageQueue.length;
    ++i
  ) {
    if (messageQueue[i].tag === tag) {
      messageQueue[i] = {
        tag: tag,
        data: data,
        attempts: 0,
        success: onSuccess,
        failure: onFailure
      };

      pumpMessages();
      return;
    }
  }

  messageQueue.push({
    tag: tag,
    data: data,
    attempts: 0,
    success: onSuccess,
    failure: onFailure
  });

  pumpMessages();
}

function pumpMessages() {
  if (
    activeMessage ||
    !messageQueue.length
  ) {
    return;
  }

  activeMessage =
    messageQueue.shift();

  sendActiveMessage();
}

function sendActiveMessage() {
  var message = activeMessage;

  if (!message) {
    return;
  }

  ++message.attempts;

  var settled = false;

  function finish(ok, error) {
    if (
      settled ||
      activeMessage !== message
    ) {
      return;
    }

    settled = true;

    if (
      !ok &&
      message.attempts < 3
    ) {
      messageRetryTimerId = setTimeout(
        function () {
          messageRetryTimerId = null;
          sendActiveMessage();
        },
        500 *
        Math.pow(
          2,
          message.attempts - 1
        )
      );

      return;
    }

    activeMessage = null;

    if (
      ok &&
      message.success
    ) {
      message.success();
    }

    if (!ok) {
      console.warn(
        'AppMessage ' +
        message.tag +
        ' failed: ' +
        JSON.stringify(
          error || {}
        )
      );

      if (message.failure) {
        message.failure(error);
      }
    }

    pumpMessages();
  }

  try {
    Pebble.sendAppMessage(
      message.data,

      function () {
        finish(true);
      },

      function (event) {
        finish(false, event);
      }
    );
  } catch (error) {
    finish(
      false,
      String(error)
    );
  }
}

function dropQueuedWeather() {
  messageQueue =
    messageQueue.filter(
      function (message) {
        return (
          message.tag !== 'weather'
        );
      }
    );

  // Cancel any aborted weather message that is waiting on a retry timer.
  if (
    activeMessage &&
    activeMessage.tag === 'weather' &&
    messageRetryTimerId !== null
  ) {
    clearTimeout(messageRetryTimerId);
    messageRetryTimerId = null;
    activeMessage = null;
    pumpMessages();
  }
}

function prepareConfiguration(settings) {
  var values = {
    message_type: 99
  };
  Object.keys(
    settingsByKey
  ).forEach(function (key) {
    // Preset selection and battery polling interval are phone-only.
    if (key === 'color_preset' || key === 'PhoneBatteryInterval' ||
        (key === 'complication_mode' && !supportsComplications()) ||
        (key === 'tap_to_cycle' && !isEmeryWatch()) ||
        (!isColorWatch() && (COLOR_KEYS.indexOf(key) !== -1 ||
         key === 'colored_icons' || key === 'status_colors'))) {
      return;
    }
    if (has(settings, key)) {
      values[key] =
        typeof settings[key] === 'boolean'
          ? numberBoolean(settings[key])
          : settings[key];
    }
  });

  var language =
    has(
      translations,
      settings.language
    )
      ? settings.language
      : 'EN';

  values.language = language;

  Object.keys(
    translations[language]
  ).forEach(function (key) {
    values[key] =
      translations[language][key];
  });

  // This conversion both validates declared keys and normalizes Clay values.
  return Clay.prepareSettingsForAppMessage(
    values
  );
}

function sendConfiguration(
  settings,
  onSuccess,
  onFailure
) {
  var values =
    prepareConfiguration(settings);

  pendingConfiguration =
    values;

  saveJSON(
    'timely-pending-config',
    {
      settings: settings
    }
  );

  enqueueMessage(
    'configuration',
    values,

    function () {
      if (
        pendingConfiguration ===
        values
      ) {
        pendingConfiguration =
          null;

        safeRemoveItem(
          'timely-pending-config'
        );

        batteryPluginRetryAfter = 0;
        startPolling(false);
      }

      if (onSuccess) {
        onSuccess();
      }
    },

    function (error) {
      if (pendingConfiguration === values) {
        pendingConfiguration = null;
      }

      if (onFailure) {
        onFailure(error);
      }
    }
  );
}

function retryPendingConfiguration() {
  if (pendingConfiguration) {
    return true;
  }

  var pending = storedJSON('timely-pending-config', null);
  if (!pending || !pending.settings) {
    return false;
  }

  var retrySettings = normalizeSettings(pending.settings);
  applyPhoneSettings(retrySettings);
  // The watch schedules a new request after applying the saved settings.
  // Do not fetch here: the phone cannot know the active Rotate metric.
  sendConfiguration(retrySettings);
  return true;
}

function abortWeather() {
  ++weatherGeneration;

  var oldJob =
    weatherJob;

  weatherJob = null;

  if (
    oldJob &&
    oldJob.xhr
  ) {
    try {
      oldJob.xhr.abort();
    } catch (ignore) {}
  }

  dropQueuedWeather();

  weatherRetryAfter = 0;
  permissionDeniedLogged = {};
}

function applyPhoneSettings(settings) {
  var nextCelsius =
    numberBoolean(
      settings.weather_fmt
    ) === 1;

  if (
    nextCelsius !== useCelsius ||
    !weatherNeededByPhone(settings)
  ) {
    abortWeather();
    weatherShown = false;
  }

  useCelsius = nextCelsius;

  saveJSON(
    'clay-settings',
    settings
  );
}

function extractPluginBatteryPercent(update) {
  if (
    !update ||
    !update.instances ||
    !update.instances.length ||
    !update.instances[0] ||
    !update.instances[0].properties
  ) {
    return null;
  }

  var prop = update.instances[0].properties.battery_level;
  if (prop === undefined || prop === null) {
    return null;
  }

  var value = null;
  var unit = '';
  var max = null;

  if (typeof prop === 'number') {
    value = prop;
  } else if (prop && typeof prop === 'object') {
    if (prop.numericValue && typeof prop.numericValue === 'object') {
      value = prop.numericValue.value;
      unit = typeof prop.numericValue.unit === 'string' ? prop.numericValue.unit : '';
      if (finiteNumber(prop.numericValue.max)) {
        max = prop.numericValue.max;
      }
    } else if (finiteNumber(prop.value)) {
      value = prop.value;
      unit = typeof prop.unit === 'string' ? prop.unit : '';
      if (finiteNumber(prop.max)) {
        max = prop.max;
      }
    } else if (prop.shortText && typeof prop.shortText.text === 'string') {
      var parsed = parseFloat(prop.shortText.text);
      if (finiteNumber(parsed)) {
        value = parsed;
        if (prop.shortText.text.indexOf('%') !== -1) {
          unit = '%';
        }
      }
    }
  }

  if (!finiteNumber(value) || value < 0) {
    return null;
  }

  var isPercentScale = (unit === '%' || max === 100 || value > 1);
  if (!isPercentScale && (max === 1 || (value > 0 && value < 1))) {
    value = value * 100;
  }

  if (value < 0 || value > 100) {
    return null;
  }

  return Math.round(value);
}

function clearBatteryDeferredTimer() {
  if (batteryDeferredTimerId !== null) {
    clearTimeout(batteryDeferredTimerId);
    batteryDeferredTimerId = null;
  }
}

function clearBatteryPluginRetryTimer() {
  if (batteryPluginRetryTimerId !== null) {
    clearTimeout(batteryPluginRetryTimerId);
    batteryPluginRetryTimerId = null;
  }
}

function clearNavigatorPollingInterval() {
  if (batteryIntervalId !== null) {
    clearInterval(batteryIntervalId);
    batteryIntervalId = null;
  }
}

function startNavigatorPollingInterval(settings) {
  clearNavigatorPollingInterval();
  if (
    !hasNavigatorBattery() ||
    !numberBoolean(settings.track_battery) ||
    !settings.PhoneBatteryInterval
  ) {
    return;
  }
  batteryIntervalId = setInterval(
    function () {
      updatePhoneBattery(false, true);
    },
    settings.PhoneBatteryInterval * 60000
  );
}

function scheduleBatteryDeferredSend(delayMs) {
  clearBatteryDeferredTimer();
  batteryDeferredTimerId = setTimeout(function () {
    batteryDeferredTimerId = null;
    if (latestPluginBattery !== null) {
      sendPhoneBattery(latestPluginBattery, false, true);
    }
  }, Math.max(1000, delayMs));
}

function sendPhoneBattery(percent, force, ignoreCooldown, isPluginPush) {
  var settings = readSettings();

  if (
    !numberBoolean(settings.track_battery) ||
    !settings.PhoneBatteryInterval ||
    !finiteNumber(percent) ||
    percent < 0 ||
    percent > 100
  ) {
    return;
  }

  var intervalMs = settings.PhoneBatteryInterval * 60000;
  var now = Date.now();

  if (!force) {
    if (percent === lastBatterySent) {
      clearBatteryDeferredTimer();
      return;
    }

    if (
      !ignoreCooldown &&
      lastBatterySent !== null &&
      (now - lastBatterySentTime) < intervalMs
    ) {
      if ((batteryPluginSub || isPluginPush) && batteryDeferredTimerId === null) {
        scheduleBatteryDeferredSend(intervalMs - (now - lastBatterySentTime));
      }
      return;
    }
  }

  clearBatteryDeferredTimer();

  enqueueMessage(
    'battery',

    {
      PhoneBattery: percent
    },

    function () {
      lastBatterySent = percent;
      lastBatterySentTime = Date.now();

    }
  );
}

function fetchNavigatorBattery(force, ignoreCooldown) {
  var settings = readSettings();

  if (
    !numberBoolean(settings.track_battery) ||
    !settings.PhoneBatteryInterval ||
    batteryBusy ||
    !hasNavigatorBattery()
  ) {
    return;
  }

  batteryBusy = true;

  try {
    navigator.getBattery().then(
      function (battery) {
        batteryBusy = false;

        if (!numberBoolean(readSettings().track_battery)) {
          return;
        }

        if (
          !finiteNumber(battery.level) ||
          battery.level < 0 ||
          battery.level > 1
        ) {
          return;
        }

        var percent = Math.round(battery.level * 100);
        sendPhoneBattery(percent, force, ignoreCooldown);
      },

      function (error) {
        batteryBusy = false;

        console.warn(
          'Phone battery unavailable: ' +
          error
        );
      }
    );
  } catch (error) {
    batteryBusy = false;

    console.warn(
      'Phone battery unavailable: ' +
      error
    );
  }
}

function stopBatteryPluginSubscription() {
  if (batteryFallbackTimerId !== null) {
    clearTimeout(batteryFallbackTimerId);
    batteryFallbackTimerId = null;
  }

  clearBatteryDeferredTimer();

  if (batteryPluginSub) {
    try {
      if (typeof batteryPluginSub.unsubscribe === 'function') {
        batteryPluginSub.unsubscribe();
      }
    } catch (ignore) {}
    batteryPluginSub = null;
  }

  latestPluginBattery = null;
}

function schedulePluginRetryIfNeeded() {
  clearBatteryPluginRetryTimer();
  if (hasNavigatorBattery() || !hasPluginBattery()) {
    return;
  }
  var settings = readSettings();
  if (!numberBoolean(settings.track_battery) || !settings.PhoneBatteryInterval) {
    return;
  }
  batteryPluginRetryTimerId = setTimeout(function () {
    batteryPluginRetryTimerId = null;
    startBatteryPluginSubscription();
  }, PLUGIN_ERROR_BACKOFF_MS);
}

function startBatteryPluginSubscription() {
  if (!hasPluginBattery() || batteryPluginSub || Date.now() < batteryPluginRetryAfter) {
    return;
  }

  var subFailed = false;

  try {
    var sub = Pebble.subscribeToSource({
      category: 'phone',
      item: 'phone_state',
      properties: ['battery_level'],
      onData: function (update) {
        if (subFailed) {
          return;
        }

        var percent = extractPluginBatteryPercent(update);
        if (percent === null) {
          return;
        }

        if (batteryFallbackTimerId !== null) {
          clearTimeout(batteryFallbackTimerId);
          batteryFallbackTimerId = null;
        }

        // Plugin push is live; stop any fallback polling interval so JS sleeps when steady.
        clearNavigatorPollingInterval();
        clearBatteryPluginRetryTimer();

        if (!batteryPluginLogged) {
          batteryPluginLogged = true;
          console.log('Phone state plugin active: ' + percent + '%');
        }

        batteryPluginRetryAfter = 0;
        latestPluginBattery = percent;
        sendPhoneBattery(percent, false, false, true);
      },
      onError: function (error) {
        subFailed = true;
        console.warn(
          'Phone state plugin error: ' +
          JSON.stringify(error || {})
        );

        batteryPluginRetryAfter = Date.now() + PLUGIN_ERROR_BACKOFF_MS;
        stopBatteryPluginSubscription();

        if (hasNavigatorBattery()) {
          var settings = readSettings();
          fetchNavigatorBattery(false, true);
          startNavigatorPollingInterval(settings);
        } else {
          schedulePluginRetryIfNeeded();
        }
      }
    });

    if (subFailed) {
      try {
        if (sub && typeof sub.unsubscribe === 'function') {
          sub.unsubscribe();
        }
      } catch (ignore) {}
      batteryPluginSub = null;
    } else {
      batteryPluginSub = sub;
    }
  } catch (error) {
    batteryPluginSub = null;
    batteryPluginRetryAfter = Date.now() + PLUGIN_ERROR_BACKOFF_MS;
    console.warn('Phone state plugin subscribe failed: ' + error);
    if (hasNavigatorBattery()) {
      startNavigatorPollingInterval(readSettings());
    } else {
      schedulePluginRetryIfNeeded();
    }
  }
}

function updatePhoneBattery(force, ignoreCooldown) {
  var settings = readSettings();

  if (
    !numberBoolean(settings.track_battery) ||
    !settings.PhoneBatteryInterval ||
    !isPhoneBatterySupported()
  ) {
    return;
  }

  if (hasPluginBattery() && !batteryPluginSub) {
    startBatteryPluginSubscription();
  }

  if (latestPluginBattery !== null) {
    sendPhoneBattery(latestPluginBattery, !!force, !!ignoreCooldown);
    return;
  }

  if (hasNavigatorBattery()) {
    fetchNavigatorBattery(!!force, !!ignoreCooldown);
  }
}

function startPolling(force) {
  clearNavigatorPollingInterval();
  clearBatteryDeferredTimer();
  clearBatteryPluginRetryTimer();

  if (batteryFallbackTimerId !== null) {
    clearTimeout(batteryFallbackTimerId);
    batteryFallbackTimerId = null;
  }

  var settings = readSettings();

  if (
    !numberBoolean(settings.track_battery) ||
    !settings.PhoneBatteryInterval ||
    !isPhoneBatterySupported()
  ) {
    stopBatteryPluginSubscription();
    lastBatterySent = null;
    lastBatterySentTime = 0;
    return;
  }

  if (hasPluginBattery() && Date.now() >= batteryPluginRetryAfter) {
    startBatteryPluginSubscription();

    if (latestPluginBattery !== null) {
      sendPhoneBattery(latestPluginBattery, !!force, false);
    } else if (hasNavigatorBattery()) {
      // If the plugin does not deliver a reading within 3 seconds, fall back
      // to navigator.getBattery() and periodic polling so Android stays current.
      batteryFallbackTimerId = setTimeout(function () {
        batteryFallbackTimerId = null;
        if (latestPluginBattery === null) {
          fetchNavigatorBattery(!!force, true);
          startNavigatorPollingInterval(readSettings());
        }
      }, 3000);
    }
  } else if (hasNavigatorBattery()) {
    fetchNavigatorBattery(!!force, true);
    startNavigatorPollingInterval(settings);
  } else {
    schedulePluginRetryIfNeeded();
  }
}

function validWeatherCache(
  cache,
  units
) {
  return (
    cache &&
    cache.version === 1 &&
    cache.units === units &&
    finiteNumber(
      cache.temperature
    ) &&
    cache.temperature >= -200 &&
    cache.temperature <= 200 &&
    typeof cache.icon ===
      'string' &&
    cache.icon.length === 1 &&
    finiteNumber(
      cache.timestamp
    ) &&
    cache.timestamp > 0 &&
    Date.now() >=
      cache.timestamp &&
    Date.now() -
      cache.timestamp <=
      6 * 60 * 60000
  );
}

function sendWeatherCache(cache) {
  if (
    !weatherNeededByPhone(readSettings()) ||
    cache.units !==
      (useCelsius ? 1 : 0)
  ) {
    return;
  }

  var icon = cache.icon;
  var night = isItNight();

  if (
    (
      night &&
      icon === CLIMACON.sun
    ) ||
    icon === CLIMACON.moon
  ) {
    icon =
      getMoonIcon();
  } else if (
    night &&
    icon === CLIMACON.cloud_day
  ) {
    icon = CLIMACON.cloud_night;
  }

  enqueueMessage(
    'weather',
    {
      message_type: 106,
      weather_temp:
        Math.round(
          cache.temperature
        ),
      weather_cond: icon,
      weather_fmt:
        cache.units
    }
  );

  weatherShown = true;
}

function weatherFailed(
  job,
  reason
) {
  if (
    weatherJob !== job
  ) {
    return;
  }

  weatherJob = null;

  weatherRetryAfter =
    Date.now() +
    5 * 60000;

  console.warn(
    'Weather update failed: ' +
    reason
  );
}

function weatherPermissionDenied(
  job,
  permKey,
  reason
) {
  if (
    weatherJob !== job
  ) {
    return;
  }

  weatherJob = null;

  weatherRetryAfter =
    Date.now() +
    PERMISSION_DENIED_BACKOFF_MS;

  if (!permissionDeniedLogged[permKey]) {
    permissionDeniedLogged[permKey] = true;
    console.warn(
      'Weather paused (' +
      reason +
      '). Enable in Pebble app settings to resume.'
    );
  }
}

function queryPermissionState(
  permissionName,
  callback
) {
  if (
    typeof Pebble === 'undefined' ||
    !Pebble.permissions ||
    typeof Pebble.permissions.query !== 'function'
  ) {
    callback('unknown');
    return;
  }

  try {
    var result = Pebble.permissions.query(permissionName);
    if (result && typeof result.then === 'function') {
      result.then(
        function (state) {
          var normalized =
            typeof state === 'string'
              ? state
              : (state && typeof state.state === 'string' ? state.state : 'unknown');
          callback(normalized);
        },
        function () {
          callback('unknown');
        }
      );
    } else if (typeof result === 'string') {
      callback(result);
    } else {
      callback('unknown');
    }
  } catch (ignore) {
    callback('unknown');
  }
}

function fetchWeatherAt(
  job,
  latitude,
  longitude
) {
  if (
    weatherJob !== job ||
    job.generation !==
      weatherGeneration
  ) {
    return;
  }

  if (
    !finiteNumber(latitude) ||
    !finiteNumber(longitude) ||
    Math.abs(latitude) > 90 ||
    Math.abs(longitude) > 180
  ) {
    weatherFailed(
      job,
      'invalid location'
    );

    return;
  }

  // About city/neighborhood precision, rather than transmitting exact GPS coordinates.
  latitude =
    Math.round(
      latitude * 100
    ) / 100;

  longitude =
    Math.round(
      longitude * 100
    ) / 100;

  queryPermissionState(
    'Internet/api.open-meteo.com',
    function (permState) {
      if (
        weatherJob !== job ||
        job.generation !==
          weatherGeneration
      ) {
        return;
      }

      if (permState === 'denied') {
        weatherPermissionDenied(
          job,
          'internet',
          'Internet/api.open-meteo.com denied'
        );
        return;
      }

      delete permissionDeniedLogged.internet;
      sendOpenMeteoRequest(job, latitude, longitude);
    }
  );
}

function sendOpenMeteoRequest(
  job,
  latitude,
  longitude
) {
  var request =
    new XMLHttpRequest();

  job.xhr = request;

  request.open(
    'GET',

    'https://api.open-meteo.com/v1/forecast?latitude=' +
    latitude +
    '&longitude=' +
    longitude +
    '&current=temperature_2m,weather_code' +
    (
      job.units
        ? ''
        : '&temperature_unit=fahrenheit'
    ) +
    '&timezone=auto',

    true
  );

  request.timeout = 10000;

  request.onerror =
    function () {
      weatherFailed(
        job,
        'network error'
      );
    };

  request.ontimeout =
    function () {
      weatherFailed(
        job,
        'request timed out'
      );
    };

  request.onload =
    function () {
      if (
        weatherJob !== job ||
        job.generation !==
          weatherGeneration
      ) {
        return;
      }

      if (
        request.status !== 200
      ) {
        weatherFailed(
          job,
          'HTTP ' +
          request.status
        );

        return;
      }

      try {
        var response =
          JSON.parse(
            request.responseText
          );

        var current =
          response &&
          response.current;

        if (
          !current ||
          !finiteNumber(
            current.temperature_2m
          ) ||
          current.temperature_2m <
            -200 ||
          current.temperature_2m >
            200 ||
          !finiteNumber(
            current.weather_code
          ) ||
          Math.floor(
            current.weather_code
          ) !==
            current.weather_code
        ) {
          weatherFailed(
            job,
            'invalid response values'
          );

          return;
        }

        var cache = {
          version: 1,

          temperature:
            Math.round(
              current.temperature_2m
            ),

          icon:
            has(
              WMOclimacon,
              current.weather_code
            )
              ? WMOclimacon[
                  current.weather_code
                ]
              : CLIMACON.cloud,

          units: job.units,

          timestamp:
            Date.now()
        };

        weatherJob = null;

        weatherRetryAfter = 0;

        saveJSON(
          'timely-weather-cache',
          cache
        );

        sendWeatherCache(
          cache
        );
      } catch (error) {
        weatherFailed(
          job,
          'invalid JSON'
        );
      }
    };

  try {
    request.send(null);
  } catch (error) {
    weatherFailed(
      job,
      String(error)
    );
  }
}

function requestWeather() {
  var settings =
    readSettings();

  if (
    !weatherNeededByPhone(settings)
  ) {
    return;
  }

  var units =
    useCelsius ? 1 : 0;

  var cache =
    storedJSON(
      'timely-weather-cache',
      null
    );

  var valid =
    validWeatherCache(
      cache,
      units
    );

  if (
    valid &&
    Date.now() -
      cache.timestamp <
      settings.weather_update *
        60000
  ) {
    sendWeatherCache(cache);
    return;
  }

  if (
    valid &&
    !weatherShown
  ) {
    sendWeatherCache(cache);
  }

  if (
    weatherJob ||
    Date.now() <
      weatherRetryAfter
  ) {
    return;
  }

  var job = {
    generation:
      weatherGeneration,

    units: units,

    xhr: null
  };

  weatherJob = job;

  if (
    lastCoordinates &&
    finiteNumber(
      lastCoordinates.timestamp
    ) &&
    Date.now() >=
      lastCoordinates.timestamp &&
    Date.now() -
      lastCoordinates.timestamp <
      LOCATION_CACHE_MS
  ) {
    fetchWeatherAt(
      job,
      lastCoordinates.latitude,
      lastCoordinates.longitude
    );

    return;
  }

  if (
    !navigator.geolocation
  ) {
    weatherFailed(
      job,
      'geolocation unavailable'
    );

    return;
  }

  queryPermissionState(
    'Location',
    function (permState) {
      if (
        weatherJob !== job ||
        job.generation !==
          weatherGeneration
      ) {
        return;
      }

      if (permState === 'denied') {
        weatherPermissionDenied(
          job,
          'location',
          'Location permission denied'
        );
        return;
      }

      delete permissionDeniedLogged.location;
      requestGeolocationForWeather(job);
    }
  );
}

function requestGeolocationForWeather(job) {
  try {
    navigator.geolocation
      .getCurrentPosition(
        function (position) {
          if (
            weatherJob !== job ||
            job.generation !==
              weatherGeneration
          ) {
            return;
          }

          if (
            !position ||
            !position.coords
          ) {
            weatherFailed(
              job,
              'missing coordinates'
            );

            return;
          }

          var latitude =
            Math.round(
              position.coords.latitude *
                100
            ) / 100;

          var longitude =
            Math.round(
              position.coords.longitude *
                100
            ) / 100;

          var now =
            Date.now();

          var coordinateTimestamp =
            finiteNumber(
              position.timestamp
            ) &&
            position.timestamp > 0 &&
            position.timestamp <= now
              ? position.timestamp
              : now;

          lastCoordinates = {
            latitude: latitude,
            longitude: longitude,
            timestamp:
              coordinateTimestamp
          };

          saveJSON(
            'timely-coordinates',
            lastCoordinates
          );

          fetchWeatherAt(
            job,
            latitude,
            longitude
          );
        },

        function (error) {
          weatherFailed(
            job,
            error &&
            error.message
              ? error.message
              : 'location unavailable'
          );
        },

        {
          maximumAge:
            LOCATION_CACHE_MS,

          timeout: 15000,

          enableHighAccuracy:
            false
        }
      );
  } catch (error) {
    weatherFailed(
      job,
      String(error)
    );
  }
}

function timezoneOffset() {
  return Math.round(
    new Date()
      .getTimezoneOffset() /
      15
  );
}

function announceReady() {
  var settings = readSettings();
  enqueueMessage(
    'ready',
    {
      message_type: 104,
      timezone_offset:
        timezoneOffset(),
      track_battery: isPhoneBatterySupported()
        ? numberBoolean(settings.track_battery)
        : 0
    }
  );
}

Pebble.addEventListener(
  'ready',

  function () {
    console.log(
      'Timely phone services ready'
    );

    // Resolve active watch platform after PKJS is ready so Emery settings are
    // never stripped by an early null getActiveWatchInfo() result.
    getWatchPlatform();
    getClay();

    var settings =
      readSettings();

    applyPhoneSettings(
      settings
    );

    // Battery tracking is independent of the watch-version handshake; start
    // immediately without forcing duplicate sends once a reading is cached.
    startPolling(false);

    lastCoordinates =
      storedJSON(
        'timely-coordinates',
        null
      );

    var pending =
      storedJSON(
        'timely-pending-config',
        null
      );

    if (
      pending &&
      pending.settings
    ) {
      settings =
        normalizeSettings(
          pending.settings
        );

      applyPhoneSettings(
        settings
      );

      sendConfiguration(
        settings,
        announceReady,
        announceReady
      );
    } else {
      announceReady();
    }
  }
);

Pebble.addEventListener(
  'showConfiguration',

  function () {
    // Normalize obsolete saved values before Clay renders its select controls.
    var current = readSettings();
    saveJSON('clay-settings', current);

    try {
      buildClay(current);
    } catch (error) {
      console.warn('Palette error: ' + error);
    }

    Pebble.openURL(
      getClay().generateUrl()
    );
  }
);

Pebble.addEventListener(
  'webviewclosed',

  function (event) {
    if (
      !event ||
      !event.response ||
      event.response ===
        'CANCELLED'
    ) {
      return;
    }

    try {
      var settings =
        normalizeSettings(
          getClay().getSettings(
            event.response,
            false
          )
        );

      applyPhoneSettings(settings);
      // A settings save is not a weather request. The watch knows which
      // complication is visible after applying the configuration.
      sendConfiguration(settings);
    } catch (error) {
      console.warn(
        'Configuration error: ' +
        error
      );
    }
  }
);

Pebble.addEventListener(
  'appmessage',

  function (event) {
    var payload =
      event &&
      event.payload;

    if (!payload) {
      return;
    }

    var type =
      Number(
        payload.message_type
      );

    if (
      type === 103
    ) {
      enqueueMessage(
        'timezone',

        {
          message_type: 103,
          timezone_offset:
            timezoneOffset()
        }
      );

      // If an earlier Clay save failed while disconnected, retry it on reconnect.
      retryPendingConfiguration();

      // A type-103 request is also sent on Bluetooth reconnect whenever phone
      // battery tracking is enabled. Sync immediately only if the value changed.
      updatePhoneBattery(false, true);
    } else if (
      type === 104 ||
      type === 106
    ) {
      // A not-yet-acknowledged settings save (in flight or queued in storage)
      // takes precedence over an older watch snapshot and retries immediately.
      var hasPendingConfig = retryPendingConfiguration();
      if (
        !hasPendingConfig
      ) {
        var settings =
          readSettings();

        if (
          payload.weather_fmt ===
            0 ||
          payload.weather_fmt ===
            1
        ) {
          settings.weather_fmt =
            payload.weather_fmt ===
            1;
        }

        if (
          finiteNumber(
            payload.weather_update
          ) &&
          (
            payload.weather_update === 0 ||
            payload.weather_update === 10 ||
            payload.weather_update === 15 ||
            payload.weather_update === 30 ||
            payload.weather_update === 60
          )
        ) {
          settings.weather_update =
            payload.weather_update;
        }

        if (
          payload.track_battery ===
            0 ||
          payload.track_battery ===
            1
        ) {
          settings.track_battery =
            payload.track_battery;
        }

        if (
          supportsComplications() &&
          finiteNumber(
            payload.complication_mode
          ) &&
          payload.complication_mode >=
            0 &&
          payload.complication_mode <=
            5 &&
          Math.floor(
            payload.complication_mode
          ) ===
            payload.complication_mode
        ) {
          settings.complication_mode =
            payload.complication_mode;
        }

        if (
          isEmeryWatch() &&
          (
            payload.tap_to_cycle ===
              0 ||
            payload.tap_to_cycle ===
              1
          )
        ) {
          settings.tap_to_cycle =
            payload.tap_to_cycle ===
            1;
        }

        applyPhoneSettings(
          settings
        );
      }

      if (
        type === 104
      ) {
        if (
          payload.send_watch_version !==
            undefined
        ) {
          safeSetItem(
            'version_watch',
            String(
              payload.send_watch_version
            )
          );
        }

        if (
          payload.send_config_version !==
            undefined
        ) {
          safeSetItem(
            'version_config',
            String(
              payload.send_config_version
            )
          );
        }

        // Polling already starts in the JS ready handler. Re-arm the interval
        // without forcing a duplicate battery transmission after the handshake.
        startPolling(false);
      } else if (!hasPendingConfig) {
        requestWeather();
      }
    }
  }
);

var SunCalc;

(function () {
  "use strict";

  var PI = Math.PI;
  var sin = Math.sin;
  var cos = Math.cos;
  var tan = Math.tan;
  var asin = Math.asin;
  var atan = Math.atan2;
  var acos = Math.acos;
  var rad = PI / 180;

  var dayMs =
    1000 * 60 * 60 * 24;

  var J1970 = 2440588;
  var J2000 = 2451545;

  function toJulian(date) {
    return (
      date.valueOf() /
        dayMs -
      0.5 +
      J1970
    );
  }

  function toDays(date) {
    return (
      toJulian(date) -
      J2000
    );
  }

  function getRightAscension(
    l,
    b
  ) {
    return atan(
      sin(l) *
      cos(
        rad * 23.4397
      ) -
      tan(b) *
      sin(
        rad * 23.4397
      ),

      cos(l)
    );
  }

  function getDeclination(
    l,
    b
  ) {
    return asin(
      sin(b) *
      cos(
        rad * 23.4397
      ) +
      cos(b) *
      sin(
        rad * 23.4397
      ) *
      sin(l)
    );
  }

  function getAzimuth(
    H,
    phi,
    dec
  ) {
    return atan(
      sin(H),

      cos(H) *
      sin(phi) -
      tan(dec) *
      cos(phi)
    );
  }

  function getAltitude(
    H,
    phi,
    dec
  ) {
    return asin(
      sin(phi) *
      sin(dec) +
      cos(phi) *
      cos(dec) *
      cos(H)
    );
  }

  function getSiderealTime(
    d,
    lw
  ) {
    return (
      rad *
      (
        280.16 +
        360.9856235 *
        d
      ) -
      lw
    );
  }

  function getSolarMeanAnomaly(
    d
  ) {
    return (
      rad *
      (
        357.5291 +
        0.98560028 *
        d
      )
    );
  }

  function getEquationOfCenter(
    M
  ) {
    return (
      rad *
      (
        1.9148 *
        sin(M) +
        0.02 *
        sin(2 * M) +
        0.0003 *
        sin(3 * M)
      )
    );
  }

  function getEclipticLongitude(
    M,
    C
  ) {
    return (
      M +
      C +
      rad *
      102.9372 +
      PI
    );
  }

  function getSunCoords(d) {
    var M =
      getSolarMeanAnomaly(d);

    var C =
      getEquationOfCenter(M);

    var L =
      getEclipticLongitude(
        M,
        C
      );

    return {
      dec:
        getDeclination(
          L,
          0
        ),

      ra:
        getRightAscension(
          L,
          0
        )
    };
  }

  SunCalc = {};

  SunCalc.getPosition =
    function (
      date,
      lat,
      lng
    ) {
      var lw =
        rad * -lng;

      var phi =
        rad * lat;

      var d =
        toDays(date);

      var c =
        getSunCoords(d);

      var H =
        getSiderealTime(
          d,
          lw
        ) -
        c.ra;

      return {
        azimuth:
          getAzimuth(
            H,
            phi,
            c.dec
          ),

        altitude:
          getAltitude(
            H,
            phi,
            c.dec
          )
      };
    };

  function getMoonCoords(d) {
    var L =
      rad *
      (
        218.316 +
        13.176396 *
        d
      );

    var M =
      rad *
      (
        134.963 +
        13.064993 *
        d
      );

    var F =
      rad *
      (
        93.272 +
        13.229350 *
        d
      );

    var l =
      L +
      rad *
      6.289 *
      sin(M);

    var b =
      rad *
      5.128 *
      sin(F);

    var dt =
      385001 -
      20905 *
      cos(M);

    return {
      ra:
        getRightAscension(
          l,
          b
        ),

      dec:
        getDeclination(
          l,
          b
        ),

      dist: dt
    };
  }

  SunCalc.getMoonIllumination =
    function (date) {
      var d =
        toDays(date);

      var s =
        getSunCoords(d);

      var m =
        getMoonCoords(d);

      var sdist =
        149598000;

      var phi =
        acos(
          sin(s.dec) *
          sin(m.dec) +
          cos(s.dec) *
          cos(m.dec) *
          cos(
            s.ra -
            m.ra
          )
        );

      var inc =
        atan(
          sdist *
          sin(phi),

          m.dist -
          sdist *
          cos(phi)
        );

      return {
        fraction:
          (
            1 +
            cos(inc)
          ) /
          2,

        angle:
          atan(
            cos(s.dec) *
            sin(
              s.ra -
              m.ra
            ),

            sin(s.dec) *
            cos(m.dec) -
            cos(s.dec) *
            sin(m.dec) *
            cos(
              s.ra -
              m.ra
            )
          )
      };
    };
}());

function isItNight() {
  if (
    typeof lastCoordinates ===
      'undefined' ||
    !lastCoordinates
  ) {
    return false;
  }

  var now =
    new Date();

  var sunPos =
    SunCalc.getPosition(
      now,
      lastCoordinates.latitude,
      lastCoordinates.longitude
    );

  // Matches the standard -0.83 deg sunrise/sunset solar horizon threshold
  // without UTC day-rollover or polar Invalid Date edge cases.
  return finiteNumber(sunPos.altitude) && sunPos.altitude < (-0.83 * Math.PI / 180);
}

function getMoonIcon() {
  var now =
    new Date();

  var moonInfo =
    SunCalc.getMoonIllumination(
      now
    );

  if (
    moonInfo.fraction <=
      0.05
  ) {
    return "O";
  }

  if (
    moonInfo.fraction >=
      0.95
  ) {
    return "S";
  }

  if (
    moonInfo.angle < 0
  ) {
    return (
      moonInfo.fraction <= 0.35
    )
      ? "P"
      : (
          moonInfo.fraction <= 0.65
        )
          ? "Q"
          : "R";
  }

  return (
    moonInfo.fraction <= 0.35
  )
    ? "T"
    : (
        moonInfo.fraction <= 0.65
      )
        ? "U"
        : "V";
}
