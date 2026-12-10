#ifndef TFA_PROGRESS_BAR_H__
#define TFA_PROGRESS_BAR_H__

/**
 * Draw a single "time left" bar. remaining/total are expressed in seconds.
 */
void showProgressBar(int remaining, int total);

/**
 * Count down to the next TOTP window. Returns 0 when the countdown ends.
 */
int showCountdown();

#endif // TFA_PROGRESS_BAR_H__
