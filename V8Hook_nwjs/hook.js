function() {
    if (window.__textractorBridgeInstalled) return true;
    
    function sendToTextractorBridge(text) {
        if (typeof sendToTextractor === 'function') {
            sendToTextractor(String(text));
        }
    }

    if (typeof Game_Interpreter === 'undefined') return false;
    if (Game_Interpreter.prototype._textractorHooked) return true;
    Game_Interpreter.prototype._textractorHooked = true;
        
    var _orig101 = Game_Interpreter.prototype.command101;
    Game_Interpreter.prototype.command101 = function() {
        var result = _orig101.apply(this, arguments);
        try {
            if (typeof $gameMessage !== 'undefined' && $gameMessage && $gameMessage._texts) {
                var fullText = $gameMessage._texts.join('\n');
                sendToTextractorBridge(fullText);
            }
        } catch(e) {}
        return result;
    };

    window.__textractorBridgeInstalled = true;
    return true;
})();