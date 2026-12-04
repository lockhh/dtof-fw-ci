#include "stdio.h"
#include "gd32a50x.h"
#include "gd32a50x_gpio.h"
#include "systick.h"
#include "adc.h"
#include "gd32_bz_adc.h"
#include "control.h"
#include "adc.h"
#include "ntc.h"
#include "gpio.h"
/*************************************************
NTC?R????    
?????????????   
*************************************************/
#define NTCTAB_NUM 201
//-50~150
static const float NTCTAB[NTCTAB_NUM] =
{
    348.618f, 328.643f, 309.897f, 292.300f, 275.778f, 260.262f, 245.689f, 231.997f, 219.131f, 207.037f,
    195.652f, 184.917f, 174.845f, 165.391f, 156.513f, 148.171f, 140.330f, 132.958f, 126.022f, 119.494f,
    113.347f, 107.565f, 102.116f,  96.978f,  92.132f,  87.559f,  83.242f,  79.166f,  75.316f,  71.677f,
     68.237f,  64.991f,  61.919f,  59.011f,  56.258f,  53.650f,  51.178f,  48.835f,  46.613f,  44.506f,
     42.506f,  40.600f,  38.791f,  37.073f,  35.442f,  33.892f,  32.420f,  30.920f,  29.689f,  28.423f,
     27.219f,  26.076f,  24.988f,  23.951f,  22.963f,  22.021f,  21.123f,  20.267f,  19.450f,  18.670f,
     17.926f,  17.214f,  16.534f,  15.886f,  15.266f,  14.674f,  14.108f,  13.566f,  13.049f,  12.554f,
     12.081f,  11.628f,  11.195f,  10.780f,  10.382f,  10.000f,   9.634f,   9.284f,   8.947f,   8.624f,
      8.315f,   8.018f,   7.734f,   7.461f,   7.199f,   6.948f,   6.707f,   6.475f,   6.253f,   6.039f,
      5.834f,   5.636f,   5.445f,   5.262f,   5.086f,   4.917f,   4.754f,   4.597f,   4.446f,   4.301f,
      4.161f,   4.026f,   3.896f,   3.771f,   3.651f,   3.535f,   3.423f,   3.315f,   3.211f,   3.111f,
      3.014f,   2.922f,   2.834f,   2.748f,   2.666f,   2.586f,   2.509f,   2.435f,   2.364f,   2.294f,
      2.228f,   2.163f,   2.100f,   2.040f,   1.981f,   1.925f,   1.870f,   1.817f,   1.766f,   1.716f,
      1.669f,   1.622f,   1.578f,   1.535f,   1.493f,   1.452f,   1.413f,   1.375f,   1.338f,   1.303f,//89
      1.268f,   1.234f,   1.202f,   1.170f,   1.139f,   1.110f,   1.081f,   1.053f,   1.026f,   0.999f,//99
      0.974f,   0.949f,   0.925f,   0.902f,   0.880f,   0.858f,   0.837f,   0.816f,   0.796f,   0.777f,//109
      0.758f,   0.740f,   0.722f,   0.705f,   0.688f,   0.672f,   0.656f,   0.640f,   0.625f,   0.611f,//119
      0.596f,   0.583f,   0.569f,   0.556f,   0.544f,   0.531f,   0.519f,   0.507f,   0.496f,   0.485f,//129
      0.474f,   0.464f,   0.454f,   0.444f,   0.434f,   0.424f,   0.415f,   0.406f,   0.397f,   0.389f,//139
      0.381f,   0.373f,   0.365f,   0.357f,   0.350f,   0.342f,   0.335f,   0.328f,   0.322f,   0.315f,//149
      0.309f
};
float get_res(void)
{	
	adc_sample.adc_value[NTC_TEMP_CHANNEL] = adc_sample.adc_original_value[NTC_TEMP_CHANNEL];
	float sample=adc_sample.adc_value[NTC_TEMP_CHANNEL];
	float res=0;
	res = (100 * sample / (4095-sample))*1000;//Precision is 0.001
	return res;
}
int16_t get_temp()
{
		uint8_t	i,index	= 0;
    float data_res = get_res()/1000;//临时适配
		uint16_t temperature_float=0;
		for(i=0;i<(NTCTAB_NUM-2);i++)
		{
				if((data_res<=NTCTAB[i]) && (data_res>NTCTAB[i+1]))
        {
				    index = i;	
        }
		}
    if(data_res > NTCTAB[0])
    {
        index = 0;
        data_res = NTCTAB[0];
    }
    if(data_res < NTCTAB[NTCTAB_NUM-1])
    {
        index = NTCTAB_NUM - 2;
        data_res = NTCTAB[NTCTAB_NUM - 2];
    }

		temperature_float=(data_res-NTCTAB[index+1])*100/(NTCTAB[index]-NTCTAB[index+1]);//Precision is 0.01
		return (int16_t)((index-50)*100+temperature_float);//need divide 100
        //return (int16_t)((index)*100+temperature_float);//need divide 100
}

float temperature_process(void)
{
	 float temp_ntc =(float)get_temp()/100;
	 state.ntc_temp= (int8_t)temp_ntc;
	 iic1_register_map.performance_register_map.module_temperature=state.ntc_temp;

	 /* MCU 片内结温 → I2C 0x1116，与 NTC 同周期刷新 */
	 state.mcu_temp = (int16_t)mcu_temp();
	 iic1_register_map.performance_register_map.mcu_junction_temperature = state.mcu_temp;

	 if(state.ntc_temp>=NTC_HIGH_ALARM)
	 {
			flag_of_error.over_temperature=1;		
	 }	 
	 else 
	 {
		  flag_of_error.over_temperature=0;
		 	flag_of_error.over_timer=0;
	 }
	 if(state.ntc_temp<=NTC_LOW_ALARM)
	 {
			flag_of_error.low_temperature=1;
	 }
	 else 
	 {
			
			flag_of_error.low_temperature=0;
		
			flag_of_error.low_timer=0;
	 }
	 if(flag_of_error.over_timer>NTC_HIGH_ALARM_MINIMUM_DETECT_MINTIME)
	 {
			err_record.mcu_err|=0x01;
			err_record.mcu_err_high_temp_count+=1;
		  err_record.mcu_err_high_temp_time=run_time.total_time;
		  flag_of_error.over_timer=0;
	 }
	 if(flag_of_error.low_timer>NTC_LOW_ALARM_MINIMUM_DETECT_MINTIME)
	 {
			err_record.mcu_err|=0x02;
			err_record.mcu_err_low_temp_count+=1;
		  err_record.mcu_err_low_temp_time=run_time.total_time;
		  flag_of_error.low_timer=0;
	 }
	 return temp_ntc;
}	
