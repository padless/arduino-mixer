using System.ComponentModel;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Threading;
using ArduinoMixer.ViewModels;

namespace ArduinoMixer.Controls;

public partial class PresetPicker : UserControl
{
    private static readonly Color BgDefault = Color.FromRgb(0x12, 0x16, 0x1E);
    private static readonly Color BorderDefault = Color.FromRgb(0x24, 0x2A, 0x36);
    private static readonly Color BgClean = Color.FromRgb(0x0C, 0x24, 0x30);
    private static readonly Color BorderClean = Color.FromRgb(0x0E, 0x5F, 0x75);
    private static readonly Color BgDirty = Color.FromRgb(0x16, 0x10, 0x22);
    private static readonly Color BorderDirty = Color.FromRgb(0x4C, 0x1D, 0x95);
    private static readonly Color BorderHoverClean = Color.FromRgb(0x00, 0xC8, 0xFF);
    private static readonly Color BorderHoverDirty = Color.FromRgb(0x6D, 0x28, 0xD9);
    private static readonly Color BgDisabled = Color.FromRgb(0x0A, 0x0C, 0x10);
    private static readonly Color BorderDisabled = Color.FromRgb(0x1A, 0x1E, 0x28);

    public event Action<PresetItemViewModel>? PresetApplyRequested;
    public event Action<PresetItemViewModel>? PresetDeleteRequested;

    private PresetsViewModel? _vm;
    private bool _isClosing;
    private bool _outsideHandlerAttached;
    private bool _hover;
    private SolidColorBrush? _bgBrush;
    private SolidColorBrush? _borderBrush;
    private Color _appliedBg = BgDefault;
    private Color _appliedBorder = BorderDefault;

    public PresetPicker()
    {
        InitializeComponent();
        DataContextChanged += OnDataContextChanged;
        Loaded += (_, _) =>
        {
            ResolveChromeBrushes();
            AnimateFieldChrome(animate: false);
        };
        Toggle.IsEnabledChanged += (_, _) => AnimateFieldChrome(animate: true);
        Unloaded += (_, _) => DetachVm();
    }

    private void OnDataContextChanged(object sender, DependencyPropertyChangedEventArgs e)
    {
        DetachVm();
        _vm = e.NewValue as PresetsViewModel;
        if (_vm is not null)
        {
            _vm.PropertyChanged += OnVmPropertyChanged;
            AnimateFieldChrome(animate: false);
        }
    }

    private void DetachVm()
    {
        if (_vm is null)
            return;
        _vm.PropertyChanged -= OnVmPropertyChanged;
        _vm = null;
    }

    private void OnVmPropertyChanged(object? sender, PropertyChangedEventArgs e)
    {
        if (_vm is null)
            return;

        if (e.PropertyName is nameof(PresetsViewModel.IsDirty)
            or nameof(PresetsViewModel.IsCleanSelection)
            or nameof(PresetsViewModel.HasSelection)
            or nameof(PresetsViewModel.HasPresets))
        {
            AnimateFieldChrome(animate: true);
        }

        if (e.PropertyName != nameof(PresetsViewModel.IsOpen))
            return;

        if (_vm.IsOpen)
        {
            if (!DropPopup.IsOpen && !_isClosing)
                OpenPopup();
        }
        else if (DropPopup.IsOpen && !_isClosing)
        {
            BeginClose();
        }
    }

    private void OnToggleMouseEnter(object sender, MouseEventArgs e)
    {
        _hover = true;
        AnimateFieldChrome(animate: true);
    }

    private void OnToggleMouseLeave(object sender, MouseEventArgs e)
    {
        _hover = false;
        AnimateFieldChrome(animate: true);
    }

    private void ResolveChromeBrushes()
    {
        if (Toggle.Template?.FindName("BdBackground", Toggle) is SolidColorBrush bg)
            _bgBrush = bg;
        if (Toggle.Template?.FindName("BdBorder", Toggle) is SolidColorBrush border)
            _borderBrush = border;
    }

    private void AnimateFieldChrome(bool animate)
    {
        ResolveChromeBrushes();
        if (_bgBrush is null || _borderBrush is null)
            return;

        Color bg;
        Color border;
        if (!Toggle.IsEnabled)
        {
            bg = BgDisabled;
            border = BorderDisabled;
        }
        else if (_vm?.IsDirty == true)
        {
            bg = BgDirty;
            border = _hover || _vm.IsOpen ? BorderHoverDirty : BorderDirty;
        }
        else if (_vm?.IsCleanSelection == true)
        {
            bg = BgClean;
            border = _hover || _vm.IsOpen ? BorderHoverClean : BorderClean;
        }
        else
        {
            bg = BgDefault;
            border = _hover || (_vm?.IsOpen == true) ? BorderHoverClean : BorderDefault;
        }

        // Background only when fill state changes — hover must not restart fill
        // animation (clearing it caused a purple flash back to the old base color).
        var fillChanged = bg != _appliedBg;
        _appliedBg = bg;
        _appliedBorder = border;

        if (fillChanged)
            AnimateColor(_bgBrush, bg, animate);

        AnimateColor(_borderBrush, border, animate);
    }

    private static void AnimateColor(SolidColorBrush brush, Color to, bool animate)
    {
        var from = brush.Color;
        brush.BeginAnimation(SolidColorBrush.ColorProperty, null);
        brush.Color = from;

        if (!animate || from == to)
        {
            brush.Color = to;
            return;
        }

        brush.BeginAnimation(SolidColorBrush.ColorProperty,
            new ColorAnimation(from, to, TimeSpan.FromMilliseconds(280))
            {
                EasingFunction = new CubicEase { EasingMode = EasingMode.EaseInOut },
                FillBehavior = FillBehavior.HoldEnd
            });
    }

    private void OnTogglePreviewMouseDown(object sender, MouseButtonEventArgs e)
    {
        if (!Toggle.IsEnabled)
            return;

        e.Handled = true;

        if (DropPopup.IsOpen || _isClosing)
        {
            BeginClose();
            return;
        }

        if (_vm is null || !_vm.HasPresets)
            return;

        _vm.IsOpen = true;
        OpenPopup();
        AnimateFieldChrome(animate: true);
    }

    private void OpenPopup()
    {
        if (_isClosing)
            return;

        ResetAllConfirmations();

        DropScale.BeginAnimation(ScaleTransform.ScaleYProperty, null);
        DropShift.BeginAnimation(TranslateTransform.YProperty, null);
        DropPanel.BeginAnimation(OpacityProperty, null);

        DropScale.ScaleY = 0.92;
        DropShift.Y = -6;
        DropPanel.Opacity = 0;

        DropPopup.IsOpen = true;
    }

    private void OnPopupOpened(object? sender, EventArgs e)
    {
        AttachOutsideHandler();
        Dispatcher.BeginInvoke(AnimateOpen, DispatcherPriority.Loaded);
    }

    private void AnimateOpen()
    {
        var ease = new CubicEase { EasingMode = EasingMode.EaseOut };
        var duration = TimeSpan.FromMilliseconds(180);

        DropScale.BeginAnimation(ScaleTransform.ScaleYProperty,
            new DoubleAnimation(0.92, 1, duration) { EasingFunction = ease });
        DropShift.BeginAnimation(TranslateTransform.YProperty,
            new DoubleAnimation(-6, 0, duration) { EasingFunction = ease });
        DropPanel.BeginAnimation(OpacityProperty,
            new DoubleAnimation(0, 1, TimeSpan.FromMilliseconds(150)) { EasingFunction = ease });
    }

    private void BeginClose()
    {
        if (_isClosing)
            return;

        if (!DropPopup.IsOpen)
        {
            SyncClosed();
            return;
        }

        _isClosing = true;
        DetachOutsideHandler();
        Mouse.Capture(null);

        var ease = new CubicEase { EasingMode = EasingMode.EaseIn };
        var duration = TimeSpan.FromMilliseconds(150);

        DropScale.BeginAnimation(ScaleTransform.ScaleYProperty, null);
        DropShift.BeginAnimation(TranslateTransform.YProperty, null);
        DropPanel.BeginAnimation(OpacityProperty, null);

        var scaleAnim = new DoubleAnimation(DropScale.ScaleY, 0.92, duration) { EasingFunction = ease };
        var shiftAnim = new DoubleAnimation(DropShift.Y, -6, duration) { EasingFunction = ease };
        var opacAnim = new DoubleAnimation(DropPanel.Opacity, 0, duration) { EasingFunction = ease };

        opacAnim.Completed += (_, _) =>
        {
            DropPopup.IsOpen = false;
            ResetAllConfirmations();
            SyncClosed();
            _isClosing = false;
            AnimateFieldChrome(animate: true);
        };

        DropScale.BeginAnimation(ScaleTransform.ScaleYProperty, scaleAnim);
        DropShift.BeginAnimation(TranslateTransform.YProperty, shiftAnim);
        DropPanel.BeginAnimation(OpacityProperty, opacAnim);
    }

    private void SyncClosed()
    {
        if (_vm is not null && _vm.IsOpen)
            _vm.IsOpen = false;
    }

    private void ResetAllConfirmations()
    {
        foreach (var item in FindPresetItems(PresetList))
            item.ResetConfirmState();

        if (_vm is null)
            return;
        foreach (var vm in _vm.Items)
        {
            if (vm.IsConfirming)
                vm.IsConfirming = false;
        }
    }

    private static IEnumerable<PresetListItem> FindPresetItems(DependencyObject root)
    {
        var count = VisualTreeHelper.GetChildrenCount(root);
        for (var i = 0; i < count; i++)
        {
            var child = VisualTreeHelper.GetChild(root, i);
            if (child is PresetListItem item)
                yield return item;
            foreach (var nested in FindPresetItems(child))
                yield return nested;
        }
    }

    private void AttachOutsideHandler()
    {
        if (_outsideHandlerAttached)
            return;
        Mouse.AddPreviewMouseDownOutsideCapturedElementHandler(DropPopup, OnMouseDownOutside);
        _outsideHandlerAttached = true;
        Mouse.Capture(DropPopup, CaptureMode.SubTree);
    }

    private void DetachOutsideHandler()
    {
        if (!_outsideHandlerAttached)
            return;
        Mouse.RemovePreviewMouseDownOutsideCapturedElementHandler(DropPopup, OnMouseDownOutside);
        _outsideHandlerAttached = false;
    }

    private void OnMouseDownOutside(object sender, MouseButtonEventArgs e)
    {
        if (Toggle.IsMouseOver)
            return;
        BeginClose();
    }

    private void OnItemLoaded(object sender, RoutedEventArgs e)
    {
        if (sender is not PresetListItem item)
            return;
        item.ApplyRequested -= OnApplyRequested;
        item.DeleteConfirmed -= OnDeleteConfirmed;
        item.ApplyRequested += OnApplyRequested;
        item.DeleteConfirmed += OnDeleteConfirmed;
    }

    private void OnApplyRequested(PresetItemViewModel item)
    {
        PresetApplyRequested?.Invoke(item);
        BeginClose();
    }

    private void OnDeleteConfirmed(PresetItemViewModel item)
        => PresetDeleteRequested?.Invoke(item);
}
