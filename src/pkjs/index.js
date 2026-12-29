var keys = require('message_keys');
var UNIT_STORAGE_KEY = 'temperature_unit';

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

function fetchWeatherForCoords(lat, lon) {
  var url =
    'https://api.open-meteo.com/v1/forecast?latitude=' +
    encodeURIComponent(lat) +
    '&longitude=' +
    encodeURIComponent(lon) +
    '&current=temperature_2m&temperature_unit=celsius';

  var xhr = new XMLHttpRequest();
  xhr.onload = function() {
    if (xhr.status < 200 || xhr.status >= 300) {
      console.log('MAGI-01: Open-Meteo HTTP ' + xhr.status);
      return;
    }
    try {
      var json = JSON.parse(xhr.responseText);
      if (json && json.current && typeof json.current.temperature_2m === 'number') {
        var tempCx10 = Math.round(json.current.temperature_2m * 10);
        console.log('MAGI-01: Temperature ' + json.current.temperature_2m + 'C');
        var payload = {};
        payload[keys.Temperature] = tempCx10;
        sendToWatch(payload);
      }
    } catch (e) {
      console.log('MAGI-01: Weather parse error: ' + e);
    }
  };
  xhr.onerror = function() {
    console.log('MAGI-01: Weather network error');
  };
  xhr.open('GET', url);
  xhr.send();
}

function getWeather() {
  if (!navigator.geolocation) {
    console.log('MAGI-01: Geolocation unavailable');
    return;
  }
  navigator.geolocation.getCurrentPosition(
    function(pos) {
      fetchWeatherForCoords(pos.coords.latitude, pos.coords.longitude);
    },
    function(err) {
      console.log('MAGI-01: Location error (' + err.code + '): ' + err.message);
    },
    { timeout: 15000, maximumAge: 600000 }
  );
}

function buildConfigHtml(currentUnit) {
  return (
    '<!DOCTYPE html><html><head><meta charset="utf-8">' +
    '<meta name="viewport" content="width=device-width,initial-scale=1">' +
    '<title>MAGI-01 NERV Settings</title>' +
    '<style>' +
    'body{background:#0b0b0b;color:#ffaa00;font-family:-apple-system,BlinkMacSystemFont,sans-serif;margin:0;padding:20px;}' +
    'h1{font-size:18px;letter-spacing:1px;border-left:4px solid #ffaa00;padding-left:10px;margin:0 0 18px;}' +
    '.card{border:1px solid #6b3f00;padding:16px;background:#141008;margin-bottom:18px;}' +
    'label{display:block;font-size:13px;color:#ff8800;margin-bottom:8px;letter-spacing:0.5px;}' +
    'select{width:100%;padding:10px;font-size:16px;background:#0b0b0b;color:#ffaa00;border:1px solid #ffaa00;}' +
    'p{font-size:12px;color:#b87820;margin:10px 0 0;line-height:1.4;}' +
    'button{width:100%;padding:12px;font-size:15px;font-weight:bold;letter-spacing:1px;background:#ff8800;color:#0b0b0b;border:none;cursor:pointer;}' +
    '</style></head><body>' +
    '<h1>MAGI-01 // SETTINGS</h1>' +
    '<div class="card">' +
    '<label for="unit">TEMPERATURE UNIT</label>' +
    '<select id="unit">' +
    '<option value="0"' + (currentUnit === 0 ? ' selected' : '') + '>Auto (Pebble App Units)</option>' +
    '<option value="1"' + (currentUnit === 1 ? ' selected' : '') + '>Celsius (°C)</option>' +
    '<option value="2"' + (currentUnit === 2 ? ' selected' : '') + '>Fahrenheit (°F)</option>' +
    '</select>' +
    '<p>Auto follows the Metric / Imperial setting in the Pebble app.</p>' +
    '</div>' +
    '<button id="save">SAVE</button>' +
    '<script>' +
    'document.getElementById("save").addEventListener("click",function(){' +
    'var u=parseInt(document.getElementById("unit").value,10)||0;' +
    'document.location="pebblejs://close#"+encodeURIComponent(JSON.stringify({temperature_unit:u}));' +
    '});' +
    '</script></body></html>'
  );
}

Pebble.addEventListener('ready', function() {
  console.log('MAGI-01: PebbleKit JS ready');
  getWeather();
});

Pebble.addEventListener('appmessage', function(e) {
  if (e && e.payload && (e.payload.RequestWeather || e.payload[keys.RequestWeather])) {
    getWeather();
  }
});

Pebble.addEventListener('showConfiguration', function() {
  var saved = parseInt(localStorage.getItem(UNIT_STORAGE_KEY), 10);
  if (isNaN(saved) || saved < 0 || saved > 2) {
    saved = 0;
  }
  var html = buildConfigHtml(saved);
  Pebble.openURL('data:text/html;charset=utf-8,' + encodeURIComponent(html));
});

Pebble.addEventListener('webviewclosed', function(e) {
  if (!e || !e.response || e.response === 'CANCELLED') {
    return;
  }
  try {
    var config = JSON.parse(decodeURIComponent(e.response));
    var unit = parseInt(config.temperature_unit, 10);
    if (!isNaN(unit) && unit >= 0 && unit <= 2) {
      localStorage.setItem(UNIT_STORAGE_KEY, String(unit));
      var payload = {};
      payload[keys.TemperatureUnit] = unit;
      sendToWatch(payload);
    }
  } catch (err) {
    console.log('MAGI-01: Config parse error: ' + err);
  }
});
