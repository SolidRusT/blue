// Copyright © 2014 CCP ehf.

#include "StdAfx.h"

#if __linux__
#include <mutex>
#include <unordered_map>
#endif

#if CCP_STACKLESS

//
// Custom memory allocators for Python
//
// These are primarily used to track statistics about memory allocated by Python.
//

CCP_STATS_DECLARE( pyMemory, "Blue/Memory/Python", false, CST_MEMORY, "The amount of memory allocated for Python" );

struct MeasuredAllocator
{
	MeasuredAllocator() :
		measurement{ g_ccpStatistics_pyMemory } {};
	PyMemAllocatorEx allocator;
	CcpStaticStatisticsEntry& measurement;
#if __linux__
	std::mutex allocationMutex;
	std::unordered_map<void*, size_t> allocationSizes;
#endif
};

namespace Ccp
{

void* MeasuredMalloc( void* ctx, size_t size )
{
	auto _this = reinterpret_cast<MeasuredAllocator*>( ctx );
	auto ret = _this->allocator.malloc( _this->allocator.ctx, size );
#if _WIN32
	_this->measurement.Add( int64_t( size ) );
#elif __linux__
	if( ret )
	{
		std::lock_guard lock( _this->allocationMutex );
		_this->allocationSizes[ret] = size;
		_this->measurement.Add( int64_t( size ) );
	}
#elif __APPLE__
	_this->measurement.Add( int64_t( CCPMSize( ret ) ) );
#else
#error "Unsupported platform"
#endif
	return ret;
}

void* MeasuredCalloc( void* ctx, size_t nelem, size_t size )
{
	auto _this = reinterpret_cast<MeasuredAllocator*>( ctx );
	auto ret = _this->allocator.calloc( _this->allocator.ctx, nelem, size );
#if _WIN32
	_this->measurement.Add( int64_t( nelem * size ) );
#elif __linux__
	if( ret )
	{
		auto allocationSize = nelem * size;
		std::lock_guard lock( _this->allocationMutex );
		_this->allocationSizes[ret] = allocationSize;
		_this->measurement.Add( int64_t( allocationSize ) );
	}
#elif __APPLE__
	_this->measurement.Add( int64_t( CCPMSize( ret ) ) );
#else
#error "Unsupported platform"
#endif
	return ret;
}

void* MeasuredRealloc( void* ctx, void* ptr, size_t newSize )
{
	auto _this = reinterpret_cast<MeasuredAllocator*>( ctx );
#if __linux__
	size_t prev = 0;
	if( ptr )
	{
		std::lock_guard lock( _this->allocationMutex );
		auto found = _this->allocationSizes.find( ptr );
		if( found != _this->allocationSizes.end() )
		{
			prev = found->second;
		}
	}
#else
	uint64_t prev = ptr ? CCPMSize( ptr ) : 0;
#endif
	auto ret = _this->allocator.realloc( _this->allocator.ctx, ptr, newSize );
#if _WIN32
	_this->measurement.Add( int64_t( newSize - prev ) );
#elif __linux__
	if( ret || newSize == 0 )
	{
		std::lock_guard lock( _this->allocationMutex );
		_this->allocationSizes.erase( ptr );
		if( ret )
		{
			_this->allocationSizes[ret] = newSize;
		}
		_this->measurement.Add( int64_t( newSize ) - int64_t( prev ) );
	}
#elif __APPLE__
	_this->measurement.Add( int64_t( CCPMSize( ret ) - prev ) );
#else
#error "Unsupported platform"
#endif
	return ret;
}

void MeasuredFree( void* ctx, void* ptr )
{
	auto _this = reinterpret_cast<MeasuredAllocator*>( ctx );
	if ( ptr )
	{
#if __linux__
		size_t allocationSize = 0;
		{
			std::lock_guard lock( _this->allocationMutex );
			auto found = _this->allocationSizes.find( ptr );
			if( found != _this->allocationSizes.end() )
			{
				allocationSize = found->second;
				_this->allocationSizes.erase( found );
			}
		}
		_this->measurement.Add( -int64_t( allocationSize ) );
#else
		_this->measurement.Add( -int64_t( CCPMSize( ptr ) ) );
#endif
		_this->allocator.free( _this->allocator.ctx, ptr );
	}
}
}

extern "C" BLUEIMPORT void BlueInstallPythonMemoryHooks()
{
	static MeasuredAllocator measurer{};
	static PyMemAllocatorEx override{&measurer, Ccp::MeasuredMalloc, Ccp::MeasuredCalloc, Ccp::MeasuredRealloc, Ccp::MeasuredFree };

	PyMemAllocatorEx temporaryHelper;

	// Only install an allocator for the `PYMEM_DOMAIN_RAW` because this is the allocator Python will always end up calling,
	// even from the _MEM and _OBJ domains. The reason for this is that Python's _MEM and _OBJ domains use an internal heap
	// that works on memory allocated through the _RAW domain.
	PyMem_GetAllocator( PYMEM_DOMAIN_RAW, &temporaryHelper );
	if( temporaryHelper.ctx != &override.ctx )
	{
		measurer.allocator = temporaryHelper;
		PyMem_SetAllocator( PYMEM_DOMAIN_RAW, &override );
	}
}

#endif
