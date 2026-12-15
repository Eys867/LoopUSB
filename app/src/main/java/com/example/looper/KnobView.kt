package com.example.looper

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RadialGradient
import android.graphics.RectF
import android.graphics.Shader
import android.util.AttributeSet
import android.view.MotionEvent
import android.view.View
import kotlin.math.cos
import kotlin.math.min
import kotlin.math.roundToInt
import kotlin.math.sin

/**
 * Rotary knob styled after a brushed-metal guitar pedal control.
 * Drag vertically anywhere on the knob to change the value.
 */
class KnobView @JvmOverloads constructor(
    context: Context,
    attrs: AttributeSet? = null,
    defStyleAttr: Int = 0
) : View(context, attrs, defStyleAttr) {

    var onProgressChanged: ((Int) -> Unit)? = null

    var progress: Int = 100
        set(value) {
            val clamped = value.coerceIn(0, maxProgress)
            if (clamped == field) return
            field = clamped
            invalidate()
            onProgressChanged?.invoke(clamped)
        }

    var maxProgress: Int = 200

    private val density = resources.displayMetrics.density
    private fun dp(value: Float) = value * density

    private val tickPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.parseColor("#B8B8B0")
        strokeWidth = dp(1.3f)
        strokeCap = Paint.Cap.ROUND
    }
    private val majorTickPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.parseColor("#E0E0D8")
        strokeWidth = dp(1.8f)
        strokeCap = Paint.Cap.ROUND
    }
    private val arcPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.parseColor("#B01A1A")
        style = Paint.Style.STROKE
        strokeWidth = dp(2.2f)
        strokeCap = Paint.Cap.ROUND
    }
    private val rimPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.parseColor("#151515")
        style = Paint.Style.FILL
    }
    private val rimStrokePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.parseColor("#62625C")
        style = Paint.Style.STROKE
        strokeWidth = dp(1.5f)
    }
    private val pointerShadowPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.parseColor("#050505")
        strokeWidth = dp(5f)
        strokeCap = Paint.Cap.ROUND
    }
    private val pointerPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.parseColor("#D8D8D0")
        strokeWidth = dp(2f)
        strokeCap = Paint.Cap.ROUND
    }
    private val ledPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.parseColor("#FF3030")
    }
    private val ledGlowPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.parseColor("#55FF2020")
    }
    private val capPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        shader = RadialGradient(
            0f, 0f, dp(22f),
            intArrayOf(
                Color.parseColor("#F2F2EA"),
                Color.parseColor("#A8A8A0"),
                Color.parseColor("#55554F"),
                Color.parseColor("#202020")
            ),
            floatArrayOf(0f, 0.35f, 0.75f, 1f),
            Shader.TileMode.CLAMP
        )
    }

    private var startY = 0f
    private var startProgress = 0

    init {
        isClickable = true
        contentDescription = "Rotary control"
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                startY = event.y
                startProgress = progress
                parent?.requestDisallowInterceptTouchEvent(true)
                return true
            }
            MotionEvent.ACTION_MOVE -> {
                val travel = (height.coerceAtLeast(1) * 1.15f)
                val delta = ((startY - event.y) / travel * maxProgress).roundToInt()
                progress = startProgress + delta
                return true
            }
            MotionEvent.ACTION_UP -> {
                parent?.requestDisallowInterceptTouchEvent(false)
                performClick()
                return true
            }
            MotionEvent.ACTION_CANCEL -> {
                parent?.requestDisallowInterceptTouchEvent(false)
                return true
            }
        }
        return super.onTouchEvent(event)
    }

    override fun performClick(): Boolean {
        super.performClick()
        return true
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)

        val cx = width / 2f
        val cy = height / 2f
        val outerRadius = min(width, height) / 2f - dp(10f)
        if (outerRadius <= 0f) return

        val knobRadius = outerRadius * 0.66f
        val fraction = progress.toFloat() / maxProgress.toFloat()
        val startAngle = 135f
        val sweep = 270f
        val pointerAngle = startAngle + sweep * fraction

        // Tick ring.
        val tickCount = 28
        for (i in 0..tickCount) {
            val angle = Math.toRadians((startAngle + sweep * i / tickCount).toDouble())
            val major = i % 4 == 0
            val inner = outerRadius - if (major) dp(9f) else dp(6f)
            val outer = outerRadius
            val x1 = cx + cos(angle).toFloat() * inner
            val y1 = cy + sin(angle).toFloat() * inner
            val x2 = cx + cos(angle).toFloat() * outer
            val y2 = cy + sin(angle).toFloat() * outer
            canvas.drawLine(x1, y1, x2, y2, if (major) majorTickPaint else tickPaint)
        }

        // Red progress arc.
        val arcRect = RectF(
            cx - outerRadius + dp(2f),
            cy - outerRadius + dp(2f),
            cx + outerRadius - dp(2f),
            cy + outerRadius - dp(2f)
        )
        canvas.drawArc(arcRect, startAngle, sweep * fraction, false, arcPaint)

        // Knob rim.
        canvas.drawCircle(cx, cy, knobRadius + dp(4f), rimPaint)
        canvas.drawCircle(cx, cy, knobRadius + dp(4f), rimStrokePaint)

        // Brushed metal body.
        val bodyShader = RadialGradient(
            cx - knobRadius * 0.35f,
            cy - knobRadius * 0.4f,
            knobRadius * 1.5f,
            intArrayOf(
                Color.parseColor("#E8E8E0"),
                Color.parseColor("#B0B0A8"),
                Color.parseColor("#6A6A64"),
                Color.parseColor("#2A2A28")
            ),
            floatArrayOf(0f, 0.35f, 0.72f, 1f),
            Shader.TileMode.CLAMP
        )
        val bodyPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply { shader = bodyShader }
        canvas.drawCircle(cx, cy, knobRadius, bodyPaint)

        // Fine machined rings.
        val ringPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
            style = Paint.Style.STROKE
            strokeWidth = dp(1f)
            color = Color.parseColor("#66FFFFFF")
        }
        for (i in 1..3) {
            canvas.drawCircle(cx, cy, knobRadius * (0.35f + i * 0.16f), ringPaint)
        }

        // Pointer.
        val pointerEndRadius = knobRadius * 0.82f
        val angleRad = Math.toRadians(pointerAngle.toDouble())
        val px = cx + cos(angleRad).toFloat() * pointerEndRadius
        val py = cy + sin(angleRad).toFloat() * pointerEndRadius
        canvas.drawLine(cx, cy, px, py, pointerShadowPaint)
        canvas.drawLine(cx, cy, px, py, pointerPaint)

        // Center cap.
        val capRadius = knobRadius * 0.36f
        canvas.save()
        canvas.translate(cx, cy)
        val localCapPaint = Paint(capPaint)
        localCapPaint.shader = capPaint.shader
        canvas.drawCircle(0f, 0f, capRadius, localCapPaint)
        canvas.restore()
        canvas.drawCircle(cx, cy, capRadius, Paint(Paint.ANTI_ALIAS_FLAG).apply {
            style = Paint.Style.STROKE
            strokeWidth = dp(1.2f)
            color = Color.parseColor("#3A3A36")
        })

        // Fixed red LED on the outer ring.
        val ledAngle = Math.toRadians(315.0)
        val ledX = cx + cos(ledAngle).toFloat() * (outerRadius + dp(1f))
        val ledY = cy + sin(ledAngle).toFloat() * (outerRadius + dp(1f))
        canvas.drawCircle(ledX, ledY, dp(8f), ledGlowPaint)
        canvas.drawCircle(ledX, ledY, dp(3.4f), ledPaint)
    }

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val width = MeasureSpec.getSize(widthMeasureSpec)
        val height = MeasureSpec.getSize(heightMeasureSpec)
        val size = if (height == 0) width else height
        setMeasuredDimension(
            resolveSize(size, widthMeasureSpec),
            resolveSize(size, heightMeasureSpec)
        )
    }
}
