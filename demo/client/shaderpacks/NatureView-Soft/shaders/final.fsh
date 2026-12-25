#version 330 compatibility

uniform sampler2D colortex0;

in vec2 texcoord;
out vec4 fragColor;

float hash12(vec2 p) {
	vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.x + p3.y) * p3.z);
}

void main() {
	vec3 color = texture(colortex0, texcoord).rgb;
	color = pow(max(color, vec3(0.0)), vec3(0.965));

	float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
	color = mix(vec3(luma), color, 1.12);
	color = (color - 0.5) * 1.075 + 0.5;

	// Cool open shadows, warm sunlit rock and snow.
	vec3 shadowTint = vec3(0.92, 0.975, 1.06);
	vec3 highlightTint = vec3(1.055, 1.015, 0.95);
	color *= mix(shadowTint, highlightTint, smoothstep(0.12, 0.88, luma));

	// A restrained blue veil near the horizon.
	float horizon = exp(-abs(texcoord.y - 0.52) * 8.5);
	color += vec3(0.018, 0.032, 0.052) * horizon * (1.0 - 0.35 * luma);

	vec2 centered = texcoord * 2.0 - 1.0;
	color *= 1.0 - 0.105 * smoothstep(0.35, 1.45, dot(centered, centered));

	// Fine dither avoids banding in fog and clear sky gradients.
	float dither = (hash12(gl_FragCoord.xy) - 0.5) / 255.0;
	fragColor = vec4(clamp(color + dither, 0.0, 1.0), 1.0);
}
