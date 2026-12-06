#version 330

// Input
in vec2 texture_coord;

// Uniform properties
uniform sampler2D textureImage;
uniform ivec2 screenSize;
uniform int flipVertical;
uniform int outputMode = 2; // 0: original, 1: grayscale, 2: blur, 3: median

// Output
layout(location = 0) out vec4 out_color;

// Local variables
vec2 textureCoord = vec2(texture_coord.x, (flipVertical != 0) ? 1 - texture_coord.y : texture_coord.y); // Flip texture


vec4 grayscale()
{
    vec4 color = texture(textureImage, textureCoord);
    float gray = 0.21 * color.r + 0.71 * color.g + 0.07 * color.b; 
    return vec4(gray, gray, gray,  0);
}


vec4 blur(int blurRadius)
{
    vec2 texelSize = 1.0f / screenSize;
    vec4 sum = vec4(0);
    for(int i = -blurRadius; i <= blurRadius; i++)
    {
        for(int j = -blurRadius; j <= blurRadius; j++)
        {
            sum += texture(textureImage, textureCoord + vec2(i, j) * texelSize);
        }
    }
        
    float samples = pow((2 * blurRadius + 1), 2);
    return sum / samples;
}


// Median filter on GPU: computes ordered vector of intensities and median value for each window
vec4 median(int medianRadius)
{
    vec2 texelSize = 1.0f / screenSize;

    // Window capacity up to radius 3 (7x7 = 49 samples)
    const int MAX_SAMPLES = 49;
    float intensities[MAX_SAMPLES];
    vec4 colors[MAX_SAMPLES];

    int r = clamp(medianRadius, 1, 3);
    int count = 0;

    // Collect neighborhood pixel colors and calculate their intensities
    for (int i = -r; i <= r; i++)
    {
        for (int j = -r; j <= r; j++)
        {
            vec4 col = texture(textureImage, textureCoord + vec2(i, j) * texelSize);
            float intensity = 0.21 * col.r + 0.71 * col.g + 0.07 * col.b;
            intensities[count] = intensity;
            colors[count] = col;
            count++;
        }
    }

    // Sort the intensity vector and reorder corresponding colors
    for (int i = 0; i < count - 1; i++)
    {
        for (int j = i + 1; j < count; j++)
        {
            if (intensities[i] > intensities[j])
            {
                float tempI = intensities[i];
                intensities[i] = intensities[j];
                intensities[j] = tempI;

                vec4 tempC = colors[i];
                colors[i] = colors[j];
                colors[j] = tempC;
            }
        }
    }

    // The median value is located at the center of the sorted intensity vector
    int medianIndex = count / 2;
    return colors[medianIndex];
}


void main()
{
    switch (outputMode)
    {
        case 1:
        {
            out_color = grayscale();
            break;
        }

        case 2:
        {
            out_color = blur(3);
            break;
        }

        case 3:
        {
            out_color = median(2);
            break;
        }

        default:
            out_color = texture(textureImage, textureCoord);
            break;
    }
}
