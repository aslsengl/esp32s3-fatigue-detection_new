#ifndef SCALER_PARAMS_H
#define SCALER_PARAMS_H

// Windowed Features Scaler Parameters
// Features: ['position_mean', 'position_std', 'position_trend', 'left_mean', 'left_std', 'right_mean', 'right_std', 'total_std', 'lr_diff_mean', 'crossing_rate', 'max_deviation', 'left_avg']

const float scaler_mean[12] = {
    -0.000380f, 0.177573f, -0.000096f, 449.254452f, 11.455932f, 448.874415f, 177.629218f, 80.709067f, -0.380038f, 4.992475f, 0.301338f, 449.095736f
};

const float scaler_scale[12] = {
    0.056669f, 0.031459f, 0.251668f, 3.877732f, 3.414695f, 56.602074f, 31.214126f, 54.524580f, 56.669489f, 1.493837f, 0.042695f, 12.019325f
};

#endif // SCALER_PARAMS_H
