// Small countdown helper shared by OTP resend buttons and login lock-outs.
export const mmss = (seconds) => `${Math.floor(seconds / 60)}:${String(seconds % 60).padStart(2, "0")}`;

/**
 * Counts down from `seconds` to 0, calling onTick(left) every second (and once immediately).
 * Returns a stop() function. The time always comes from the server, never from a guess.
 */
export function countdown(seconds, onTick, onDone = () => {}) {
  let left = Math.max(0, Math.ceil(seconds));
  let timer = null;
  const stop = () => { clearInterval(timer); timer = null; };
  const tick = () => {
    onTick(left);
    if (left <= 0) { stop(); onDone(); return; }
    left -= 1;
  };
  timer = setInterval(tick, 1000);
  tick();
  return stop;
}
