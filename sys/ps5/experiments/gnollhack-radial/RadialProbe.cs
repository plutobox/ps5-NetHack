using System.Runtime.InteropServices;
using GnollHackX;

public static class RadialProbe
{
    // Inputs are normalized stick axes, with positive Y pointing down.
    // Return the confirmed slot or -1 when no item was activated.
    [UnmanagedCallersOnly(EntryPoint = "nh_radial_probe")]
    public static int Select(double x, double y)
    {
        var page = new GHRadialPage("Commands", 8);
        for (int slot = 0; slot < page.SlotCount; ++slot)
            page.Slots[slot] = new GHRadialItem { Tag = slot };

        var definition = new GHRadialMenuDefinition
        {
            MenuId = "nethack-probe",
            StickArmedAtOpen = true,
        };
        definition.Pages.Add(page);

        var state = new GHRadialMenuState(1000);
        state.Open(definition, 0);
        state.UpdateStick(x, y, 0.016);
        var result = state.Apply(GHRadialInput.Confirm, 16);

        return result.Has(GHRadialEffects.Activated) ? (int) result.Item.Tag : -1;
    }
}
