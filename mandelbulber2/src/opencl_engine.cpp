/**
 * Mandelbulber v2, a 3D fractal generator       ,=#MKNmMMKmmßMNWy,
 *                                             ,B" ]L,,p%%%,,,§;, "K
 * Copyright (C) 2017-24 Mandelbulber Team     §R-==%w["'~5]m%=L.=~5N
 *                                        ,=mm=§M ]=4 yJKA"/-Nsaj  "Bw,==,,
 * This file is part of Mandelbulber.    §R.r= jw",M  Km .mM  FW ",§=ß., ,TN
 *                                     ,4R =%["w[N=7]J '"5=],""]]M,w,-; T=]M
 * Mandelbulber is free software:     §R.ß~-Q/M=,=5"v"]=Qf,'§"M= =,M.§ Rz]M"Kw
 * you can redistribute it and/or     §w "xDY.J ' -"m=====WeC=\ ""%""y=%"]"" §
 * modify it under the terms of the    "§M=M =D=4"N #"%==A%p M§ M6  R' #"=~.4M
 * GNU General Public License as        §W =, ][T"]C  §  § '§ e===~ U  !§[Z ]N
 * published by the                    4M",,Jm=,"=e~  §  §  j]]""N  BmM"py=ßM
 * Free Software Foundation,          ]§ T,M=& 'YmMMpM9MMM%=w=,,=MT]M m§;'§,
 * either version 3 of the License,    TWw [.j"5=~N[=§%=%W,T ]R,"=="Y[LFT ]N
 * or (at your option)                   TW=,-#"%=;[  =Q:["V""  ],,M.m == ]N
 * any later version.                      J§"mr"] ,=,," =="""J]= M"M"]==ß"
 *                                          §= "=C=4 §"eM "=B:m|4"]#F,§~
 * Mandelbulber is distributed in            "9w=,,]w em%wJ '"~" ,=,,ß"
 * the hope that it will be useful,                 . "K=  ,=RMMMßM"""
 * but WITHOUT ANY WARRANTY;                            .'''
 * without even the implied warranty
 * of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 * You should have received a copy of the GNU General Public License
 * along with Mandelbulber. If not, see <http://www.gnu.org/licenses/>.
 *
 * ###########################################################################
 *
 * Authors: Krzysztof Marczak (buddhi1980@gmail.com), Robert Pancoast (RobertPancoast77@gmail.com)
 *
 *  Created on: 3 maj 2017
 *      Author: krzysztof
 */

#include "opencl_engine.h"

#include <iostream>
#include <memory>
#include <sstream>

#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>

#include "error_message.hpp"
#include "opencl_hardware.h"
#include "parameters.hpp"
#include "system_directories.hpp"
#include "write_log.hpp"

cOpenClEngine::cOpenClEngine(cOpenClHardware *_hardware) : QObject(_hardware), hardware(_hardware)
{
#ifdef USE_OPENCL
	programsLoaded = false;
	readyForRendering = false;
	kernelCreated = false;
	locked = false;
	useBuildCache = true;
	useFastRelaxedMath = false;
	doublePrecision = false;

	clKernels.append(std::shared_ptr<cl::Kernel>());
	clQueues.append(std::shared_ptr<cl::CommandQueue>());
	outputBuffers.append(listOfBuffers());
	inputAndOutputBuffers.append(listOfBuffers());
	inputBuffers.append(listOfBuffers());

#endif

	connect(this, SIGNAL(showErrorMessage(QString, cErrorMessage::enumMessageType, QWidget *)),
		gErrorMessage, SLOT(slotShowMessage(QString, cErrorMessage::enumMessageType, QWidget *)));
}

cOpenClEngine::~cOpenClEngine()
{
#ifdef USE_OPENCL
#endif
}

#ifdef USE_OPENCL

bool cOpenClEngine::checkErr(cl_int err, QString functionName)
{
	if (err != CL_SUCCESS)
	{
		qCritical() << "OpenCl ERROR: " << functionName << " (" << err << ")";
		return false;
	}
	else
		return true;
}

bool cOpenClEngine::Build(const QByteArray &programString, QString *errorText, bool quiet)
{
	if (hardware->getClDevices().size() > 0 && hardware->getEnabledDevices().size() > 0)
	{
		// Enabled devices are a subset of all platform devices, and their order is
		// not the same as the worker list. Keep the selected-device information in
		// that same order for both the cache key and the per-device build options.
		const QList<cOpenClDevice::sDeviceInformation> selectedDevicesInfo =
			hardware->getSelectedDevicesInformation();

		// Compiler flags affect the generated binary, so they must be part of the
		// kernel cache key. Changing -cl-fast-relaxed-math or a register cap used
		// to reuse an incompatible cached binary.
		std::string buildFlags = "-w -cl-denorms-are-zero -cl-mad-enable";
		// -cl-single-precision-constant would silently truncate every double
		// literal to float, so it must never be used in double precision mode.
		if (!doublePrecision) buildFlags += " -cl-single-precision-constant";
		if (useFastRelaxedMath) buildFlags += " -cl-fast-relaxed-math";

		// calculating hash code of the program
		QCryptographicHash hashCryptProgram(QCryptographicHash::Md4);
		hashCryptProgram.addData(programString);
		// recompile also if selected devices changed
		for (int d = 0; d < selectedDevicesInfo.size(); d++)
		{
			hashCryptProgram.addData(selectedDevicesInfo[d].hash);
		}
		// Kernel cache must be keyed by precision too. The generated source normally
		// contains the DOUBLE_PRECISION define, but including an explicit marker in
		// this hash guarantees that a cached binary can never be reused across
		// precisions, even if the source text is identical.
		hashCryptProgram.addData(doublePrecision ? "-DDOUBLE_PRECISION" : "-DOPENCL_SINGLE");
		hashCryptProgram.addData(buildFlags.c_str());
		QByteArray hashProgram = hashCryptProgram.result();

		// calculating hash code of build parameters
		QCryptographicHash hashCryptBuildParams(QCryptographicHash::Md4);
		hashCryptBuildParams.addData(definesCollector.toLocal8Bit());
		// Some build options (currently the exact Mandelbox constants for sm_70) are
		// generated per device and are not part of definesCollector. They change the
		// compiled code, so they must participate in the "recompile needed" decision;
		// otherwise a changed Mandelbox constant would silently keep the previous
		// kernel. They are already part of the per-device cache key below.
		hashCryptBuildParams.addData(deviceSpecificDefines.toLocal8Bit());
		hashCryptBuildParams.addData(buildFlags.c_str());
		// Kernel cache must be keyed by precision: the generated source and the
		// host-side constant/dynamic layouts both depend on it.
		hashCryptBuildParams.addData(doublePrecision ? "-DDOUBLE_PRECISION" : "-DOPENCL_SINGLE");
		QByteArray hashBuildParams = hashCryptBuildParams.result();

		definesCollector += " -DCODEHASH=" + QString(hashProgram.toHex());

		hashCryptProgram.addData(definesCollector.toLocal8Bit());
		QByteArray hashBuildCache = hashCryptProgram.result();

		if (!useBuildCache) DeleteKernelCache();

		// if program is different than in previous run
		if (!(hashProgram == lastProgramHash && hashBuildParams == lastBuildParametersHash
					&& useBuildCache))
		{
			lastBuildParametersHash = hashBuildParams;
			lastProgramHash = hashProgram;

			// collecting all parts of program
			cl::Program::Sources sources;
			sources.emplace_back(programString.constData(), size_t(programString.length()));

			// creating cl::Program
			cl_int err = 0;

			// Creates a program from source strings and Context.
			// Context initialized with support for multiple devices.
			// Therefore cl::Program initialized with device vector
			// Does not compile or link the program.

			clPrograms.clear();
			for (int d = 0; d < hardware->getEnabledDevices().size(); d++)
			{
				clPrograms.append(
					std::shared_ptr<cl::Program>(new cl::Program(*hardware->getContext(d), sources, &err)));
			}

			if (checkErr(err, "cl::Program()"))
			{
				std::string buildParams = buildFlags;
				buildParams.append(" -DOPENCL_KERNEL_CODE");
				buildParams += definesCollector.toUtf8().constData();

				WriteLogString("Build parameters", buildParams.c_str(), 2);

				// cl::Program::Build (compiles and links) a multi-device program executable
				// compiles and links for multiple devices simultaneously

				QList<cl::Device *> enabledDevices = hardware->getEnabledDevices();
				QStringList deviceCacheStrings;
				bool anyDeviceFailed = false;
				for (int d = 0; d < hardware->getEnabledDevices().size(); d++)
				{
					std::vector<cl::Device> oneDevice;
					oneDevice.push_back(*enabledDevices[d]);

					// NVIDIA's OpenCL compiler otherwise assumes the architecture of the
					// first device in the platform. That breaks mixed-generation systems
					// (for example RTX 3070 Ti sm_86 plus Tesla V100 sm_70). Give each
					// build an explicit SM target when the device reports its capability.
					std::string deviceBuildParams = buildParams;
					std::string nvArchParam;
					const cOpenClDevice::sDeviceInformation &deviceInfo = selectedDevicesInfo[d];
					if (deviceInfo.nvidiaComputeCapabilityMajor > 0)
					{
						nvArchParam = " -cl-nv-arch sm_";
						nvArchParam += std::to_string(deviceInfo.nvidiaComputeCapabilityMajor);
						nvArchParam += std::to_string(deviceInfo.nvidiaComputeCapabilityMinor);
					}
					// Exact Mandelbox constants help the V100 (sm_70), the
					// register-capped RTX 3070 Ti (sm_86), and the RTX 4000/5000
					// series (sm_89/sm_120) kernels.
					const int nvMajor = deviceInfo.nvidiaComputeCapabilityMajor;
					const int nvMinor = deviceInfo.nvidiaComputeCapabilityMinor;
					const bool exactConstantsArch =
						(nvMajor == 7 && nvMinor == 0)
						|| (nvMajor == 8 && (nvMinor == 6 || nvMinor == 9))
						|| (nvMajor == 12 && nvMinor == 0);
					if (exactConstantsArch
							&& !deviceSpecificDefines.isEmpty())
					{
						deviceBuildParams += " ";
						deviceBuildParams += deviceSpecificDefines.toUtf8().constData();
					}

					// Register caps for the main fractal kernel in double mode. The
					// 96-cap entry is the historical tuning for the other formulas;
					// Mandelbox kernels are smaller after the DE/rotation changes and
					// prefer 128 on sm_70 and 160 on sm_86. All caps are applied only
					// when the scene enables the V100 register-cap feature.
					int regCap = 0;
					if (doublePrecision && GetKernelName() == "fractal3D"
							&& definesCollector.contains("OPENCL_V100_REGISTER_CAP"))
					{
						const bool mandelboxFast = definesCollector.contains("MANDELBOX_FAST_RADIUS");
						const int major = deviceInfo.nvidiaComputeCapabilityMajor;
						const int minor = deviceInfo.nvidiaComputeCapabilityMinor;
						if (major == 7 && minor == 0) regCap = mandelboxFast ? 128 : 96;
						else if (major == 8 && minor == 6 && mandelboxFast) regCap = 160;
					}
					if (regCap > 0)
					{
						deviceBuildParams += " -cl-nv-maxrregcount=" + std::to_string(regCap);
					}

					// Register caps for single-precision full-engine kernels. ptxas's
					// default allocation can leave the fp32 kernel above an occupancy
					// cliff. Keep this independent of the double-only
					// OPENCL_V100_REGISTER_CAP path above. Specialized single-node /
					// hybrid kernels have much lower live state and prefer tighter caps;
					// generic tree kernels spill too much and use 128.
					if (!doublePrecision && GetKernelName() == "fractal3D"
							&& definesCollector.contains("FULL_ENGINE"))
					{
						const int major = deviceInfo.nvidiaComputeCapabilityMajor;
						const int minor = deviceInfo.nvidiaComputeCapabilityMinor;
						const bool specializedDistance =
							definesCollector.contains("SINGLE_FRACTAL_NODE")
							|| definesCollector.contains("SINGLE_HYBRID_NODE");
						int fp32RegCap = 0;
						if (major == 8 && minor == 6) // RTX 3000 series (Ampere)
						{
							fp32RegCap = specializedDistance ? 64 : 128;
						}
						else if (major == 8 && minor == 9) // RTX 4000 series (Ada Lovelace)
						{
							fp32RegCap = specializedDistance ? 64 : 128;
						}
						else if (major == 12 && minor == 0) // RTX 5000 series (Blackwell consumer)
						{
							fp32RegCap = specializedDistance ? 64 : 128;
						}
						else if (major == 7 && minor == 0) // Volta
						{
							fp32RegCap = specializedDistance ? 56 : 128;
						}
						if (fp32RegCap > 0)
						{
							deviceBuildParams +=
								" -cl-nv-maxrregcount=" + std::to_string(fp32RegCap);
						}

						// On sm_86, sm_89 and sm_120 inlining the specialized distance
						// estimator removes call/stack overhead and was faster across
						// tested scenes. sm_70 keeps the out-of-line form, which is
						// faster on heavy scenes. These newer archs also use the FMA
						// polynomial sin/cos path so their extra FP32 lanes replace
						// MUFU work.
						const bool inlineDistanceArch =
							(major == 8 && (minor == 6 || minor == 9))
							|| (major == 12 && minor == 0);
						if (inlineDistanceArch)
						{
							deviceBuildParams += " -DOPENCL_INLINE_DISTANCE_FP32";
						}
					}

					// Keep all per-device tuning in the no-arch fallback params: some
					// drivers reject the explicit -cl-nv-arch value (for example sm_120),
					// and the retry must still apply exact constants, register caps and
					// fp32 inlining. Append the arch flag only after taking this snapshot.
					std::string deviceBuildParamsNoArch = deviceBuildParams;
					const bool addedNvArch = !nvArchParam.empty();
					if (addedNvArch) deviceBuildParams += nvArchParam;

					QCryptographicHash deviceCacheHash(QCryptographicHash::Md4);
					deviceCacheHash.addData(hashBuildCache);
					deviceCacheHash.addData(deviceBuildParams.c_str());
					// Bump when the fallback behavior changes so PTX produced without
					// per-device tuning is never reused with the tuning flags.
					deviceCacheHash.addData("nv-arch-fallback-v2");
					const QString deviceCacheString = deviceCacheHash.result().toHex();
					deviceCacheStrings.append(deviceCacheString);

					QFile CurrentFile(systemDirectories.GetOpenCLCacheFolder() + QDir().separator()
														+ deviceCacheString + QString("%1").arg(d));

					// try to load program from cache
					bool loadedFromCache = false;
					if (CurrentFile.open(QIODevice::ReadOnly))
					{
						QByteArray dataFile = CurrentFile.readAll();
						cl::Program::Binaries binaries;
						binaries.push_back({dataFile.data(), dataFile.length()});
						std::vector<cl_int> binaryStatus;

						clPrograms[d] = std::shared_ptr<cl::Program>(
							new cl::Program(*hardware->getContext(d), oneDevice, binaries, &binaryStatus, &err));

						if (err == CL_SUCCESS)
						{
							// NVIDIA caches PTX rather than final SASS. Build options such as
							// -cl-nv-maxrregcount are applied by ptxas at load time, so they
							// must be passed again when the cached PTX is rebuilt.
							if (deviceInfo.deviceVersion.contains("CUDA", Qt::CaseInsensitive))
							{
								err = clPrograms[d]->build(oneDevice, deviceBuildParams.c_str());
								if (err != CL_SUCCESS && addedNvArch)
								{
									WriteLog("OpenCL: cached binary build with -cl-nv-arch failed, retrying without it", 1);
									clPrograms[d] = std::shared_ptr<cl::Program>(new cl::Program(
										*hardware->getContext(d), oneDevice, binaries, &binaryStatus, &err));
									if (err == CL_SUCCESS)
										err = clPrograms[d]->build(oneDevice, deviceBuildParamsNoArch.c_str());
								}
							}
							else
								err = clPrograms[d]->build(oneDevice);
							loadedFromCache = (err == CL_SUCCESS);
						}
					}

					// A cached binary can become unusable after a driver update or when
					// the cache key belongs to another device. Fall back to compiling
					// the source instead of failing the whole render.
					if (!loadedFromCache)
					{
						clPrograms[d] = std::shared_ptr<cl::Program>(
							new cl::Program(*hardware->getContext(d), sources, &err));
						if (err == CL_SUCCESS)
						{
							err = clPrograms[d]->build(oneDevice, deviceBuildParams.c_str());
						}

						// Some NVIDIA drivers reject the explicit SM target (for example
						// when the reported capability is not accepted by that compiler).
						// Retry without the vendor flag rather than failing the render.
						if (err != CL_SUCCESS && addedNvArch)
						{
							WriteLog("OpenCL: build with -cl-nv-arch failed, retrying without it", 1);
							clPrograms[d] = std::shared_ptr<cl::Program>(
								new cl::Program(*hardware->getContext(d), sources, &err));
							if (err == CL_SUCCESS)
							{
								err = clPrograms[d]->build(oneDevice, deviceBuildParamsNoArch.c_str());
							}
						}
					}

					// Keep the per-device result. A failure on one device must not be
					// hidden by a successful build of a later device; otherwise the
					// binary save below would query a program that has no binary.
					if (err != CL_SUCCESS) anyDeviceFailed = true;
				}

				if (!anyDeviceFailed && checkErr(err, "program->build()"))
				{
					WriteLog("OpenCl kernel program successfully compiled", 2);

					for (int d = 0; d < hardware->getEnabledDevices().size(); d++)
					{
						std::vector<size_t> sizes;
						err = clPrograms[d]->getInfo(CL_PROGRAM_BINARY_SIZES, &sizes);
						if (err != CL_SUCCESS || sizes.empty())
						{
							// A program without a device binary cannot be cached. Keep
							// rendering (the kernel is usable) and retry next time.
							WriteLog("OpenCL program binary is not available for this device", 0);
							continue;
						}
						WriteLogInt("Program size", int(sizes[0]), 2);

						// save program to disk cache
						char **binariesData = new char *[1];
						binariesData[0] = new char[sizes[0]];
						cl::Program *prog = clPrograms[d].get();
						clGetProgramInfo(
							(*prog)(), CL_PROGRAM_BINARIES, sizeof(binariesData), binariesData, nullptr);
						QByteArray openclBinary(binariesData[0], sizes[0]);
						QFile newFile(systemDirectories.GetOpenCLCacheFolder() + QDir().separator()
													+ deviceCacheStrings[d] + QString("%1").arg(d));
						if (newFile.open(QIODevice::WriteOnly))
						{
							newFile.write(openclBinary);
						}
						delete[] binariesData[0];
						delete[] binariesData;
					}
					return true;
				}
				else
				{
					std::stringstream errorMessageStream;
					for (int d = 0; d < hardware->getEnabledDevices().size(); d++)
					{
						errorMessageStream << "Device #" << d << "\nOpenCL Build log:\n"
															 << clPrograms[d]->getBuildInfo<CL_PROGRAM_BUILD_LOG>(
																		*hardware->getEnabledDevices().at(d))
															 << std::endl;
					}
					std::string buildLogText = errorMessageStream.str();

					*errorText = QString::fromStdString(errorMessageStream.str());

					std::cerr << buildLogText;

					if (!quiet)
					{
						emit EmitErrorMessage(
							QObject::tr("Error during compilation of OpenCL program\n") + errorText->left(500),
							cErrorMessage::errorMessage, nullptr);
					}

					lastBuildParametersHash.clear();
					lastProgramHash.clear();

					return false;
				}
			}
			else
			{
				if (!quiet)
				{
					emit EmitErrorMessage(
						QObject::tr("OpenCL %1 cannot be created!").arg(QObject::tr("program")),
						cErrorMessage::errorMessage, nullptr);
				}
				return false;
			}
		}
		else
		{
			WriteLog("Re-compile is not needed", 2);
			return true;
		}
	}
	else
	{
		emit EmitErrorMessage(QObject::tr("No devices to use for OpenCL! Check program preferences."),
			cErrorMessage::errorMessage, nullptr);
		return false;
	}
}

bool cOpenClEngine::CreateKernel4Program(std::shared_ptr<const cParameterContainer> params)
{
	if (programsLoaded)
	{
		quint64 jobSizeMultiplier = quint64(params->Get<int>("opencl_job_size_multiplier"));
		// Large tiles are fastest on a single GPU, but with multiple GPUs the
		// tile count must stay high enough to keep every device busy. Scale the
		// configured multiplier by the number of enabled devices (the default
		// 24 becomes 6 with two GPUs).
		const int deviceCount = hardware->getEnabledDevices().size();
		if (deviceCount > 1)
		{
			jobSizeMultiplier =
				qMax(quint64(2), jobSizeMultiplier / quint64(2 * deviceCount));
		}
		optimalJob.jobSizeMultiplier = jobSizeMultiplier;

		if (CreateKernels())
		{
			InitOptimalJob(params);
			return true;
		}
	}
	return false;
}

bool cOpenClEngine::CreateKernels()
{
	cl_int err;
	clKernels.clear();
	bool wasNoError = true;

	for (int d = 0; d < hardware->getEnabledDevices().size(); d++)
	{
		clKernels.append(std::shared_ptr<cl::Kernel>(
			new cl::Kernel(*clPrograms[d].get(), GetKernelName().toLatin1().constData(), &err)));

		if (!checkErr(err, QString("Device #%1: cl::Kernel()").arg(d))) wasNoError = false;
	}

	if (wasNoError)
	{
		size_t workGroupSize = 0;

		for (int d = 0; d < hardware->getEnabledDevices().size(); d++)
		{
			clKernels[d]->getWorkGroupInfo(
				*hardware->getEnabledDevices().at(d), CL_KERNEL_WORK_GROUP_SIZE, &workGroupSize);

			WriteLogInt("Get info for device", d, 2);
			WriteLogSizeT("CL_KERNEL_WORK_GROUP_SIZE", workGroupSize, 2);

			size_t workGroupSizeOptimalMultiplier = 0;

			clKernels[d]->getWorkGroupInfo(*hardware->getEnabledDevices().at(d),
				CL_KERNEL_PREFERRED_WORK_GROUP_SIZE_MULTIPLE, &workGroupSizeOptimalMultiplier);
			WriteLogSizeT(
				"CL_KERNEL_PREFERRED_WORK_GROUP_SIZE_MULTIPLE", workGroupSizeOptimalMultiplier, 2);

			size_t privateMemSize = 0;
			cl_int privateMemErr = clKernels[d]->getWorkGroupInfo(
				*hardware->getEnabledDevices().at(d), CL_KERNEL_PRIVATE_MEM_SIZE, &privateMemSize);
			if (privateMemErr == CL_SUCCESS)
			{
				WriteLogSizeT("CL_KERNEL_PRIVATE_MEM_SIZE", privateMemSize, 2);
			}
			else
			{
				privateMemSize = 0;
				WriteLog(QStringLiteral("CL_KERNEL_PRIVATE_MEM_SIZE is not available"), 2);
			}

			// In double mode prefer 64 work-items per group. On both sm_70
			// (Tesla V100) and sm_86 (RTX 3070 Ti) this measured faster than 128
			// or 256: it keeps the same register-limited occupancy as 128 but
			// gives the scheduler twice as many resident blocks. Single precision
			// keeps the previous 128-work-item default.
			size_t localWorkSize = doublePrecision ? 64 : 128;
			if (!doublePrecision && definesCollector.contains("FULL_ENGINE"))
			{
				// 8x8 (64 threads) measured faster than 16x8/128 across tested
				// fp32 full-engine scenes on both sm_70 and sm_86.
				localWorkSize = 64;
			}
			if (workGroupSize < localWorkSize)
				localWorkSize = (workGroupSize >= 64) ? 64 : workGroupSize;
			if (localWorkSize == 0) localWorkSize = 1;

			if (d == 0)
			{
				optimalJob.workGroupSize = workGroupSize;
				optimalJob.localWorkSize = localWorkSize;
				optimalJob.kernelPrivateMemSize = privateMemSize;
				optimalJob.workGroupSizeOptimalMultiplier =
					workGroupSizeOptimalMultiplier * optimalJob.jobSizeMultiplier;
			}
			else
			{
				optimalJob.workGroupSize = qMin(quint64(workGroupSize), optimalJob.workGroupSize);
				optimalJob.localWorkSize = qMin(quint64(localWorkSize), optimalJob.localWorkSize);
				optimalJob.kernelPrivateMemSize =
					qMax(quint64(privateMemSize), optimalJob.kernelPrivateMemSize);
				optimalJob.workGroupSizeOptimalMultiplier =
					qMax(workGroupSizeOptimalMultiplier * optimalJob.jobSizeMultiplier,
						optimalJob.workGroupSizeOptimalMultiplier);
				;
			}
		}

		kernelCreated = true;
		return true;
	}
	else
	{
		emit EmitErrorMessage(QObject::tr("OpenCL %1 cannot be created!").arg(QObject::tr("kernel")),
			cErrorMessage::errorMessage, nullptr);
		kernelCreated = false;
	}
	return false;
}

void cOpenClEngine::InitOptimalJob(std::shared_ptr<const cParameterContainer> params)
{
	quint64 width = params->Get<int>("image_width");
	quint64 height = params->Get<int>("image_height");
	quint64 memoryLimitByUser = params->Get<int>("opencl_memory_limit") * 1024UL * 1024UL;
	quint64 pixelCnt = width * height;

	cOpenClDevice::sDeviceInformation deviceInfo = hardware->getSelectedDevicesInformation().at(0);

	optimalJob.stepSize = optimalJob.workGroupSize * optimalJob.workGroupSizeOptimalMultiplier;

	qint64 exp = qint64(log(sqrt(double(optimalJob.stepSize + 1))) / log(2.0));

	optimalJob.stepSizeX = quint64(pow(2.0, double(exp)));
	optimalJob.stepSizeY = optimalJob.stepSize / optimalJob.stepSizeX;

	//	optimalJob.stepSizeX = 1;
	//	optimalJob.stepSizeY = 1;

	optimalJob.workGroupSizeMultiplier = optimalJob.workGroupSizeOptimalMultiplier;
	optimalJob.lastProcessingTime = 1.0;

	quint64 maxAllocMemSize = quint64(deviceInfo.maxMemAllocSize);
	quint64 memSize = memoryLimitByUser;
	if (maxAllocMemSize > 0 && maxAllocMemSize * 0.75 < memoryLimitByUser)
	{
		memSize = quint64(maxAllocMemSize * 0.75);
	}
	if (optimalJob.sizeOfPixel != 0)
	{
		optimalJob.jobSizeLimit = memSize / optimalJob.sizeOfPixel;
	}
	else
	{
		optimalJob.jobSizeLimit = pixelCnt;
	}

	WriteLogSizeT("cOpenClEngine::InitOptimalJob(): stepSize", optimalJob.stepSize, 2);
	WriteLogSizeT("cOpenClEngine::InitOptimalJob(): stepSizeX", optimalJob.stepSizeX, 2);
	WriteLogSizeT("cOpenClEngine::InitOptimalJob(): stepSizeY", optimalJob.stepSizeY, 2);
}

bool cOpenClEngine::CreateCommandQueue()
{
	if (hardware->ContextCreated())
	{
		cl_int err;
		bool wasNoError = true;

		clQueues.clear();

		for (int d = 0; d < hardware->getEnabledDevices().size(); d++)
		{
			clQueues.append(std::shared_ptr<cl::CommandQueue>(new cl::CommandQueue(
				*hardware->getContext(d), *hardware->getEnabledDevices().at(d), 0, &err)));

			if (!checkErr(err, QString("Device #%1: cl::CommandQueue()").arg(d))) wasNoError = false;
		}

		if (wasNoError)
		{
			readyForRendering = true;
			return true;
		}
		else
		{
			emit EmitErrorMessage(
				QObject::tr("OpenCL %1 cannot be created!").arg(QObject::tr("command queue")),
				cErrorMessage::errorMessage, nullptr);
			readyForRendering = false;
			return false;
		}
	}
	return false;
}

void cOpenClEngine::UpdateOptimalJobStart(quint64 pixelsLeft)
{
	optimalJob.timer.restart();
	optimalJob.timer.start();
	double processingCycleTime = optimalJob.optimalProcessingCycle;

	optimalJob.workGroupSizeMultiplier *= processingCycleTime / optimalJob.lastProcessingTime;

	quint64 maxWorkGroupSizeMultiplier = pixelsLeft / optimalJob.workGroupSize;

	if (optimalJob.workGroupSizeMultiplier > maxWorkGroupSizeMultiplier)
		optimalJob.workGroupSizeMultiplier = maxWorkGroupSizeMultiplier;

	if (optimalJob.workGroupSizeMultiplier * optimalJob.workGroupSize > optimalJob.jobSizeLimit)
		optimalJob.workGroupSizeMultiplier = optimalJob.jobSizeLimit / optimalJob.workGroupSize;

	if (optimalJob.workGroupSizeMultiplier < optimalJob.workGroupSizeOptimalMultiplier)
		optimalJob.workGroupSizeMultiplier = optimalJob.workGroupSizeOptimalMultiplier;

	optimalJob.stepSize = optimalJob.workGroupSizeMultiplier * optimalJob.workGroupSize;

	//	qDebug() << "lastProcessingTime" << optimalJob.lastProcessingTime;
	//	qDebug() << "stepSize:" << optimalJob.stepSize;
}

void cOpenClEngine::Reset()
{
	lastBuildParametersHash.clear();
	lastProgramHash.clear();
	definesCollector.clear();
}

void cOpenClEngine::UpdateOptimalJobEnd()
{
	optimalJob.lastProcessingTime = optimalJob.timer.nsecsElapsed() / 1e9;
}

void cOpenClEngine::Lock()
{
	locked = true;
	lock.lock();
}

void cOpenClEngine::Unlock()
{

	lock.unlock();

	locked = false;
}

void cOpenClEngine::DeleteKernelCache()
{
// Delete NVIDIA driver build cache
#ifdef _WIN32
	QDir dir(QDir::homePath() + "/AppData/Roaming/NVIDIA/ComputeCache/");
#else
	QDir dir(QDir::homePath() + "/.nv/ComputeCache/");
#endif
	if (dir.exists()) dir.removeRecursively();
	if (!dir.exists()) QDir().mkdir(dir.absolutePath());

	QDir dirCache(systemDirectories.GetOpenCLCacheFolder());
	if (dirCache.exists()) dirCache.removeRecursively();
	if (!dirCache.exists()) QDir().mkdir(dirCache.absolutePath());
}

bool cOpenClEngine::PreAllocateBuffers(std::shared_ptr<const cParameterContainer> params)
{
	ReleaseMemory();
	RegisterInputOutputBuffers(params);

	cl_int err;

	if (hardware->ContextCreated())
	{

		for (int d = 0; d < inputAndOutputBuffers.size(); d++)
		{
			for (auto &inputAndOutputBuffer : inputAndOutputBuffers[d])
			{
				inputAndOutputBuffer.ptr.reset(
					new char[inputAndOutputBuffer.size()], sClInputOutputBuffer::Deleter);
				inputAndOutputBuffer.clPtr.reset(
					new cl::Buffer(*hardware->getContext(d), CL_MEM_READ_WRITE | CL_MEM_COPY_HOST_PTR,
						inputAndOutputBuffer.size(), inputAndOutputBuffer.ptr.get(), &err));
				if (!checkErr(err, "new cl::Buffer(...) for " + inputAndOutputBuffer.name))
				{
					emit EmitErrorMessage(
						QObject::tr("OpenCL %1 cannot be created!").arg(inputAndOutputBuffer.name),
						cErrorMessage::errorMessage, nullptr);
					return false;
				}
			}
		}

		for (int d = 0; d < outputBuffers.size(); d++)
		{
			for (auto &outputBuffer : outputBuffers[d])
			{
				outputBuffer.ptr.reset(new char[outputBuffer.size()], sClInputOutputBuffer::Deleter);
				outputBuffer.clPtr.reset(
					new cl::Buffer(*hardware->getContext(d), CL_MEM_WRITE_ONLY | CL_MEM_USE_HOST_PTR,
						outputBuffer.size(), outputBuffer.ptr.get(), &err));
				if (!checkErr(err, "new cl::Buffer(...) for " + outputBuffer.name))
				{
					emit EmitErrorMessage(QObject::tr("OpenCL %1 cannot be created!").arg(outputBuffer.name),
						cErrorMessage::errorMessage, nullptr);
					return false;
				}
			}
		}

		for (int d = 0; d < inputBuffers.size(); d++)
		{
			for (auto &inputBuffer : inputBuffers[d])
			{
				inputBuffer.ptr.reset(new char[inputBuffer.size()], sClInputOutputBuffer::Deleter);
				inputBuffer.clPtr.reset(new cl::Buffer(*hardware->getContext(d),
					CL_MEM_READ_ONLY | CL_MEM_USE_HOST_PTR, inputBuffer.size(), inputBuffer.ptr.get(), &err));
				if (!checkErr(err, "new cl::Buffer(...) for " + inputBuffer.name))
				{
					emit EmitErrorMessage(QObject::tr("OpenCL %1 cannot be created!").arg(inputBuffer.name),
						cErrorMessage::errorMessage, nullptr);
					return false;
				}
			}
		}
	}
	else
	{
		emit EmitErrorMessage(
			QObject::tr("OpenCL context is not ready"), cErrorMessage::errorMessage, nullptr);
		return false;
	}

	return true;
}

void cOpenClEngine::ReleaseMemory()
{
	for (auto &i : outputBuffers)
	{
		for (auto &outputBuffer : i)
		{
			outputBuffer.ptr.reset();
			outputBuffer.clPtr.reset();
		}
		i.clear();
	}

	for (auto &i : inputBuffers)
	{
		for (auto &inputBuffer : i)
		{
			inputBuffer.ptr.reset();
			inputBuffer.clPtr.reset();
		}
		i.clear();
	}

	for (auto &i : inputAndOutputBuffers)
	{
		for (auto &inputAndOutputBuffer : i)
		{
			inputAndOutputBuffer.ptr.reset();
			inputAndOutputBuffer.clPtr.reset();
		}
		i.clear();
	}
}

bool cOpenClEngine::WriteBuffersToQueue()
{
	for (int d = 0; d < inputBuffers.size(); d++)
	{
		for (auto &inputBuffer : inputBuffers[d])
		{
			cl_int err = clQueues[d]->enqueueWriteBuffer(
				*inputBuffer.clPtr, CL_TRUE, 0, inputBuffer.size(), inputBuffer.ptr.get());
			if (!checkErr(err, "CommandQueue::enqueueWriteBuffer(...) for " + inputBuffer.name))
			{
				emit EmitErrorMessage(QObject::tr("Cannot enqueue writing OpenCL %1").arg(inputBuffer.name),
					cErrorMessage::errorMessage, nullptr);
				return false;
			}
		}

		int err = clQueues[d]->finish();
		if (!checkErr(err, "CommandQueue::finish() - write buffers"))
		{
			emit EmitErrorMessage(
				QObject::tr("Cannot finish writing OpenCL buffers"), cErrorMessage::errorMessage, nullptr);
			return false;
		}
	}

	for (int d = 0; d < inputAndOutputBuffers.size(); d++)
	{
		for (auto &inputAndOutputBuffer : inputAndOutputBuffers[d])
		{
			cl_int err = clQueues[d]->enqueueWriteBuffer(*inputAndOutputBuffer.clPtr, CL_TRUE, 0,
				inputAndOutputBuffer.size(), inputAndOutputBuffer.ptr.get());
			if (!checkErr(err, "CommandQueue::enqueueWriteBuffer(...) for " + inputAndOutputBuffer.name))
			{
				emit EmitErrorMessage(
					QObject::tr("Cannot enqueue writing OpenCL %1").arg(inputAndOutputBuffer.name),
					cErrorMessage::errorMessage, nullptr);
				return false;
			}
		}
		int err = clQueues[d]->finish();
		if (!checkErr(err, "CommandQueue::finish() - write buffers"))
		{
			emit EmitErrorMessage(
				QObject::tr("Cannot finish writing OpenCL buffers"), cErrorMessage::errorMessage, nullptr);
			return false;
		}
	}
	return true;
}

bool cOpenClEngine::ReadBuffersFromQueue(int deviceIndex)
{
	cl_int err = 0;
	for (auto &outputBuffer : outputBuffers[deviceIndex])
	{
		err = clQueues[deviceIndex]->enqueueReadBuffer(
			*outputBuffer.clPtr, CL_FALSE, 0, outputBuffer.size(), outputBuffer.ptr.get());
		if (!checkErr(err, "CommandQueue::enqueueReadBuffer() for " + outputBuffer.name))
		{
			emit EmitErrorMessage(
				QObject::tr("Cannot enqueue reading OpenCL buffers %1").arg(outputBuffer.name),
				cErrorMessage::errorMessage, nullptr);
			return false;
		}
	}

	if (deviceIndex < inputAndOutputBuffers.size())
	{
		for (auto &inputAndOutputBuffer : inputAndOutputBuffers[deviceIndex])
		{
			err = clQueues[deviceIndex]->enqueueReadBuffer(*inputAndOutputBuffer.clPtr, CL_FALSE, 0,
				inputAndOutputBuffer.size(), inputAndOutputBuffer.ptr.get());
			if (!checkErr(err, "CommandQueue::enqueueReadBuffer() for " + inputAndOutputBuffer.name))
			{
				emit EmitErrorMessage(
					QObject::tr("Cannot enqueue reading OpenCL buffers %1. \nCalculation probably took too "
											"long and triggered timeout error in graphics driver.")
						.arg(inputAndOutputBuffer.name),
					cErrorMessage::errorMessage, nullptr);
				return false;
			}
		}
	}

	err = clQueues[deviceIndex]->finish();
	if (!checkErr(err, "CommandQueue::finish() - read buffers"))
	{
		emit EmitErrorMessage(
			QObject::tr("Cannot finish reading OpenCL output buffers\nCalculation probably took too "
									"long and triggered timeout error in graphics driver."),
			cErrorMessage::errorMessage, nullptr);
		return false;
	}

	return true;
}

bool cOpenClEngine::AssignParametersToKernel(int deviceIndex, int randomSeedOffset)
{
	uint argIterator = 0;
	if (deviceIndex < inputBuffers.size())
	{
		for (auto &inputBuffer : inputBuffers[deviceIndex])
		{
			int err = clKernels[deviceIndex]->setArg(argIterator++, *inputBuffer.clPtr);
			if (!checkErr(
						err, "kernel->setArg(" + QString::number(argIterator) + ") for " + inputBuffer.name))
			{
				emit EmitErrorMessage(
					QObject::tr("Cannot set OpenCL argument for %1").arg(inputBuffer.name),
					cErrorMessage::errorMessage, nullptr);
				return false;
			}
		}
	}
	for (auto &outputBuffer : outputBuffers[deviceIndex])
	{
		int err = clKernels[deviceIndex]->setArg(argIterator++, *outputBuffer.clPtr);
		if (!checkErr(
					err, "kernel->setArg(" + QString::number(argIterator) + ") for " + outputBuffer.name))
		{
			emit EmitErrorMessage(QObject::tr("Cannot set OpenCL argument for %1").arg(outputBuffer.name),
				cErrorMessage::errorMessage, nullptr);
			return false;
		}
	}
	if (deviceIndex < inputAndOutputBuffers.size())
	{
		for (auto &inputAndOutputBuffer : inputAndOutputBuffers[deviceIndex])
		{
			int err = clKernels[deviceIndex]->setArg(argIterator++, *inputAndOutputBuffer.clPtr);
			if (!checkErr(err, "kernel->setArg(" + QString::number(argIterator) + ") for "
													 + inputAndOutputBuffer.name))
			{
				emit EmitErrorMessage(
					QObject::tr("Cannot set OpenCL argument for %1").arg(inputAndOutputBuffer.name),
					cErrorMessage::errorMessage, nullptr);
				return false;
			}
		}
	}
	return AssignParametersToKernelAdditional(argIterator, deviceIndex, randomSeedOffset);
}

void cOpenClEngine::AddInclude(QByteArray &program, const QString &filePath)
{
	program.append(QString("\n#include \"" + filePath + "\"\n").toUtf8());
}

#endif
