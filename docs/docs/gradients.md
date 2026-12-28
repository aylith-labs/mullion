# Gradient backgrounds

A background of soft spots of color, which can move slowly.

1. Open a profile and go to **Appearance → Background gradient**.
2. Under **Start from**, choose one that comes close, or select **Add a color**.
3. Move the sliders. The preview at the top of the page changes as you do.

Each color has a place, from the left and from the top, and a size. The background color of your
color scheme shows between them. Make a color see-through in its color picker to soften it. If you
also have a background image, it is drawn on top of the gradient.

## Motion

- **None**: it stands still.
- **Drift**: each color wanders around its place.
- **Breathe**: the colors grow and shrink.
- **Orbit**: all of it turns, once in two minutes.

It stops by itself while the window can't be seen, while Windows saves battery, and if you turned
off **Animation effects** in Windows. A gradient that moves keeps your graphics card a little busier
than one that doesn't. In a high contrast theme there is no gradient.

## In settings.json

```json
{
    "name": "Ubuntu",
    "backgroundGradient": [
        "#7a3cff66 15% 20% 60%",
        "#00c2a866 85% 75% 70%"
    ],
    "backgroundGradientMotion": "drift"
}
```

Each line is a color, how far it is from the left, how far from the top, and its size, which is a
share of the pane's longer side. There can be 12. Two more digits after the color say how solid it
is, from `00` to `ff`. The motion is `none`, `drift`, `breathe` or `orbit`.
