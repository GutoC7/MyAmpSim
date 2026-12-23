package com.gutoc7.myampsim.remote;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.drawable.Drawable;
import android.os.SystemClock;
import android.util.AttributeSet;
import android.view.View;

/** The logo. While the app is searching, rings spread out from it. */
public final class SearchView extends View {
    private static final int NUM_RINGS = 3;
    private static final float SECONDS_PER_RING = 3.6f;

    private final Drawable logo;
    private final Paint ring = new Paint(Paint.ANTI_ALIAS_FLAG);
    private boolean searching = true;

    public SearchView(Context context, AttributeSet attributes) {
        super(context, attributes);
        logo = context.getDrawable(R.drawable.logo);
        ring.setColor(context.getColor(R.color.accent));
        ring.setStyle(Paint.Style.STROKE);
        ring.setStrokeWidth(2 * getResources().getDisplayMetrics().density);
    }

    void setSearching(boolean isSearching) {
        searching = isSearching;
        invalidate();
    }

    @Override
    protected void onDraw(Canvas canvas) {
        float centreX = getWidth() / 2f, centreY = getHeight() / 2f;
        float outer = Math.min(centreX, centreY) - ring.getStrokeWidth();
        float inner = outer * 0.5f;

        // Rings that stand still when the search is over, or when animations are turned off on the device
        boolean moving = searching && ValueAnimator.areAnimatorsEnabled();
        float time = moving ? SystemClock.uptimeMillis() / 1000f / SECONDS_PER_RING : 0.5f;
        for (int i = 0; i < NUM_RINGS; ++i) {
            float progress = (time + (float) i / NUM_RINGS) % 1f;
            float fadeIn = Math.min(1f, progress * 5f);
            ring.setAlpha(Math.round((searching ? 150 : 60) * fadeIn * (1f - progress)));
            canvas.drawCircle(centreX, centreY, inner + (outer - inner) * progress, ring);
        }

        int half = Math.round(outer * 0.56f), x = Math.round(centreX), y = Math.round(centreY);
        logo.setBounds(x - half, y - half, x + half, y + half);
        logo.draw(canvas);
        if (moving) postInvalidateOnAnimation();
    }
}
