using System.Runtime.InteropServices;
using GnollHackX;

public static class GamepadAim
{
    // Keep the ordinal values in sync with ps5_pad_aim_op.
    private enum Operation { Reset, Set, Sector, Press, Release, Poll }

    private static readonly GHGamepadAimStepper Stepper = new(400, 90);
    private static uint _lastTick;
    private static long _elapsed;

    // One controller on the game thread. The host supplies SDL's 32-bit
    // millisecond clock, which can wrap during a session.
    [UnmanagedCallersOnly(EntryPoint = "nh_gamepad_aim")]
    public static int Update(int operation, int value, uint tick)
    {
        if ((Operation)operation != Operation.Sector)
        {
            _elapsed += unchecked(tick - _lastTick);
            _lastTick = tick;
        }

        switch ((Operation)operation)
        {
            case Operation.Reset:
                Stepper.Reset();
                _elapsed = 0;
                break;
            case Operation.Set:
                Stepper.SetAim(value, _elapsed);
                break;
            case Operation.Sector:
                return Stepper.Sector;
            case Operation.Press:
                return Stepper.PressConfirm(_elapsed, value != 0) ? Stepper.Sector : -1;
            case Operation.Release:
                Stepper.ReleaseConfirm();
                break;
            case Operation.Poll:
                if (Stepper.IsStepDue(_elapsed))
                {
                    Stepper.NoteStepSent(_elapsed);
                    return Stepper.Sector;
                }
                break;
        }
        return -1;
    }
}
