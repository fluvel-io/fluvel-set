Image Filtering
===============

This module provides image preprocessing and enhancement algorithms used
throughout Fluvel IP.

The filtering framework includes spatial and temporal smoothing filters,
edge-preserving diffusion methods, morphological operators and reusable
processing pipelines. These algorithms are commonly used to prepare images
for segmentation and shape-analysis tasks.


References
----------

Pietro Perona and Jitendra Malik,
*Scale-Space and Edge Detection Using Anisotropic Diffusion*,
IEEE Transactions on Pattern Analysis and Machine Intelligence,
12(7):629–639, 1990.

Simon Perreault and Patrick Hébert,
*Median Filtering in Constant Time*,
IEEE Transactions on Image Processing,
16(9):2389–2394, 2007.

Marcel van Herk,
*A Fast Algorithm for Local Minimum and Maximum Filters on Rectangular and Octagonal Kernels*,
Pattern Recognition Letters,
13(7):517–521, 1992.


Median Filter in Constant Time
------------------------------

For large kernels, the median filter follows the algorithm of Perreault and
Hébert: the histograms of the columns are kept from one line to the next, so the
cost per pixel does not depend on the radius of the kernel.

.. raw:: html

   <div class="fluvel-figure">
     <a href="../../_static/median_perreault.svg" target="_blank">
       <img src="../../_static/median_perreault.svg" alt="Median filter in constant time"
            style="max-width:900px; width:100%; height:auto;">
     </a>
   </div>


Related Components
------------------

- :cpp:class:`fluvel_ip::filter::TemporalMean`


Smoothing
---------

Each filter is available as stateless functions, convenient for one-off
use, and as a class that keeps its buffers between calls, which is faster
when many images are filtered.

.. doxygenfile:: mean_filter.hpp

.. doxygenfile:: mean_filter_3x3.hpp

.. doxygenfile:: mean_filter_sliding.hpp

.. doxygenfile:: median_filter.hpp

.. doxygenfile:: temporal_mean.hpp

Anisotropic Diffusion
---------------------

.. doxygenfile:: anisotropic_diffusion.hpp

Morphology
----------

.. doxygenfile:: morpho.hpp

.. doxygenfile:: naive_morpho.hpp

.. doxygenfile:: van_herk_morpho.hpp

Volume Filters
--------------

The filters of the volume preprocessing: Gaussian, median and anisotropic diffusion in 3D.

.. doxygenfile:: volume_filters.hpp

Processing Pipeline
-------------------

The parameters of the filters and the pipeline that applies them in sequence,
with reusable buffers.

.. doxygenfile:: processing_params.hpp

.. doxygenfile:: image_pipeline.hpp

Noise
-----

.. doxygennamespace:: fluvel_ip::noise
   :members:

Pixel-wise Operations
---------------------

.. doxygennamespace:: fluvel_ip::pixelwise
   :members:

Pipeline
--------

.. doxygenclass:: fluvel_ip::ImagePipeline
   :members:

.. doxygenstruct:: fluvel_ip::ProcessingParams
   :members:
