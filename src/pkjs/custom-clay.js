// Runs inside the Clay settings page (Clay serializes this function with
// toString(), so it must stay self-contained).
module.exports = function () {
  var clayConfig = this;

  clayConfig.on(clayConfig.EVENTS.AFTER_BUILD, function () {
    function item(key) { return clayConfig.getItemByMessageKey(key); }

    // Auto can't fall back to weather while weather updates are Off (the watch
    // shows steps instead), so show Steps and lock the choice until they're on.
    var interval = item('weather_update');
    var fallback = item('auto_fallback');
    if (interval && fallback) {
      var syncFallback = function () {
        if (String(interval.get()) === '0') {
          fallback.set('0');
          fallback.disable();
        } else {
          fallback.enable();
        }
      };
      syncFallback();
      interval.on('change', syncFallback);
    }
  });
};
