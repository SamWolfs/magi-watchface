var keys = require('message_keys');

var weatherSubscription = null;
var latestWeatherPayload = null;

function sendToWatch(dict) {
  Pebble.sendAppMessage(
    dict,
    function() {
      console.log('MAGI-01: AppMessage sent: ' + JSON.stringify(dict));
    },
    function(err) {
      console.log('MAGI-01: AppMessage failed: ' + JSON.stringify(err));
    }
  );
}

function sendLatestWeather() {
  if (!latestWeatherPayload) {
    return;
  }
  sendToWatch(latestWeatherPayload);
}

function normalizeUnit(unit) {
  if (typeof unit !== 'string') {
    return '°';
  }
  var trimmed = unit.trim();
  if (!trimmed) {
    return '°';
  }
  var upper = trimmed.replace(/°/g, '').trim().toUpperCase();
  if (upper === 'C' || upper === 'CELSIUS') {
    return '°C';
  }
  if (upper === 'F' || upper === 'FAHRENHEIT') {
    return '°F';
  }
  if (upper === 'K' || upper === 'KELVIN') {
    return 'K';
  }
  if (upper === 'R' || upper === 'RANKINE') {
    return '°R';
  }
  return trimmed;
}

function formatTemperature(tempProp) {
  if (!tempProp) {
    return null;
  }

  var nv = tempProp.numericValue;
  if (nv && typeof nv.value === 'number' && !isNaN(nv.value)) {
    return String(Math.round(nv.value)) + normalizeUnit(nv.unit);
  }
  if (typeof nv === 'number' && !isNaN(nv)) {
    return String(Math.round(nv)) + '°';
  }
  if (tempProp.shortText && typeof tempProp.shortText.text === 'string') {
    var text = tempProp.shortText.text.trim();
    if (text) {
      return text;
    }
  }
  return null;
}

function subscribeToWeather() {
  if (typeof Pebble.subscribeToSource !== 'function') {
    console.log('MAGI-01: Pebble Plugin API unavailable on this host');
    return;
  }

  if (weatherSubscription && typeof weatherSubscription.unsubscribe === 'function') {
    weatherSubscription.unsubscribe();
    weatherSubscription = null;
  }

  weatherSubscription = Pebble.subscribeToSource({
    category: 'weather',
    item: 'location',
    properties: ['temperature'],
    onData: function(envelope) {
      if (!envelope || !envelope.instances || !envelope.instances.length) {
        console.log('MAGI-01: Weather plugin returned no instances');
        return;
      }

      var here = envelope.instances[0];
      var tempProp =
        (here && here.properties && here.properties.temperature) ||
        (here && here.temperature);
      var formatted = formatTemperature(tempProp);

      if (!formatted) {
        console.log('MAGI-01: Weather update missing temperature');
        return;
      }

      var payload = {};
      payload[keys.Temperature] = formatted;
      latestWeatherPayload = payload;
      console.log('MAGI-01: Plugin temperature ' + formatted);
      sendLatestWeather();
    },
    onError: function(err) {
      var code = err && err.code ? err.code : 'UNKNOWN';
      var message = err && err.message ? err.message : String(err);
      console.log('MAGI-01: Weather plugin error (' + code + '): ' + message);
    }
  });
}

Pebble.addEventListener('ready', function() {
  console.log('MAGI-01: PebbleKit JS ready');
  subscribeToWeather();
});

Pebble.addEventListener('appmessage', function(e) {
  if (e && e.payload && (e.payload.RequestWeather || e.payload[keys.RequestWeather])) {
    if (latestWeatherPayload) {
      sendLatestWeather();
    } else if (!weatherSubscription) {
      subscribeToWeather();
    }
  }
});
