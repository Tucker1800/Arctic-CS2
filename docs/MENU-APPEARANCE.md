# Menu appearance

The menu uses the fixed Navy glass design with a cyan curved header, glowing
navigation, hexagonal backdrop and gradient panels. The supplied Navy header
artwork lives in `assets/menu/arctic_navy_header_background.png`.

Black glass, theme selection, menu colour pickers and shade controls have been
removed. Old configuration theme fields are ignored; importing one cannot
change the Navy palette. ESP and Chams colour controls remain available.

Settings > Interface & session retains the animation controls. Animations slide
the sidebar selection and toggle knobs and fade page contents without moving
hit areas. Untrusted Mode retains its red enabled button.

Visuals > Box fill sits below Box and applies to player 2D and 3D boxes. It is
available when ESP and a box mode are enabled. The toggle defaults off, with an
opaque black fill selected. Its three-dot picker edits RGB and opacity; fill
settings are saved with configurations. Older configs load with fill off.
The 3D renderer fills the projected cuboid silhouette once, rejecting invalid
or partially behind-camera projections, then draws the existing box edges.

The bottom-left config dropdown lists saved profiles and loads a
selection immediately. It refreshes the list when opened and uses the same
validated loader as Settings. Failed loads preserve the current settings.

Double-click a slider’s numeric value to type a number directly. Enter or clicking
away commits it; Escape cancels. Float sliders accept decimals and values are
clamped to the slider limits. Opacity is edited as a percentage. Seeds and
reaction delays retain whole-number input. Disabled controls cannot be edited.
